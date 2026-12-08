#!/usr/bin/env bash
# leancc benchmark: stock `lake build` vs `leancc lake build` on a real Lake project.
#
# Usage: bench/bench.sh PROJECT_DIR TARGET [RUNS]
#   PROJECT_DIR  a Lake project inside a git checkout, with dependencies already fetched
#                (e.g. `lake exe cache get` done for Mathlib projects)
#   TARGET       the Lake target to build (e.g. a module name)
#   RUNS         cold-build repetitions per variant (default 3), interleaved stock/leancc
#
# Variants:
#   stock-noop      stock build with everything up to date (Lake's own floor)
#   stock-cold      rm -rf .lake/build; lake build TARGET
#   leancc-cold     the same through leancc with an empty cache (includes hashing every import)
#   leancc-warm     lake clean; leancc lake build TARGET (same checkout)
#   worktree-warm   fresh `git worktree add` elsewhere, then leancc lake build TARGET
#   rel-cold/rel-worktree   the same two with LEANCC_RELATIVE_PATHS=1
#
# Wall and CPU (user+sys of lake and every compiler process) come from GNU time. Results go to
# $BENCH_OUT (default /tmp/leancc-bench-results): results.txt plus per-run logs.
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
set -euo pipefail

PROJ=$(cd "$1" && pwd)
TARGET=$2
RUNS=${3:-3}
LEANCC=${LEANCC:-$(cd "$(dirname "$0")/.." && pwd)/bin/leancc}
OUT=${BENCH_OUT:-/tmp/leancc-bench-results}
REPO=$(git -C "$PROJ" rev-parse --show-toplevel)
SUB=${PROJ#"$REPO"}
SUB=${SUB#/}
mkdir -p "$OUT"
RES="$OUT/results.txt"
: > "$RES"
unset LEANCC_DIR LEANCC_LOG LEANCC_RELATIVE_PATHS LEANCC_DISABLE LEANCC_RECACHE LEANCC_READONLY

note() { echo "$*" | tee -a "$RES"; }
loadavg() { cut -d' ' -f1-3 /proc/loadavg 2>/dev/null || uptime | sed 's/.*load averages*: //'; }

# measure LABEL DIR CMD...: run CMD in DIR under GNU time, append one result line
measure() {
  local label=$1 dir=$2; shift 2
  local log="$OUT/$label.log" tf="$OUT/.time"
  local before; before=$(loadavg)
  (cd "$dir" && /usr/bin/time -f "%e %U %S" -o "$tf" "$@") > "$log" 2>&1 || { echo "FAILED: $label (see $log)"; tail -20 "$log"; exit 1; }
  local wall user sys; read -r wall user sys < "$tf"
  local cpu; cpu=$(awk -v u="$user" -v s="$sys" 'BEGIN { printf "%.1f", u + s }')
  printf '%-16s wall=%8.2fs  cpu=%8.1fs  load-before=%s\n' "$label" "$wall" "$cpu" "$before" | tee -a "$RES"
}

stats() { LEANCC_DIR=$1 "$LEANCC" stats --raw | awk -v k="$2" '$1 == k { print $2 }'; }
hitlat() { # hit latency distribution from a leancc log
  awk '$3 == "hit" { for (i = 1; i <= NF; i++) if ($(i + 1) == "ms") { print $i; break } }' "$1" | sort -n |
    awk '{ v[NR] = $1; s += $1 } END { if (NR) printf "hits=%d  mean=%.2f ms  median=%.2f ms  p95=%.2f ms  max=%.2f ms\n", NR, s / NR, v[int((NR + 1) / 2)], v[int(NR * 0.95 + 0.999)], v[NR] }'
}
worktree() { # worktree NAME: fresh git worktree sharing the dependency checkout (hard links)
  local wt="$OUT/wt-$1"
  git -C "$REPO" worktree remove --force "$wt" 2>/dev/null || true
  rm -rf "$wt"
  git -C "$REPO" worktree add -q --detach "$wt"
  mkdir -p "$wt/$SUB/.lake"
  cp -al "$PROJ/.lake/packages" "$wt/$SUB/.lake/packages" 2>/dev/null ||
    cp -R "$PROJ/.lake/packages" "$wt/$SUB/.lake/packages" # no hard links (e.g. BSD cp): full copy
  echo "$wt/$SUB"
}

note "# leancc benchmark: $(basename "$REPO")/$SUB target $TARGET, $RUNS runs, $(date -u +%Y-%m-%dT%H:%MZ)"
note "# host: $(nproc) hardware threads, $(awk '/MemTotal/ { printf "%.0f GiB", $2 / 1048576 }' /proc/meminfo 2>/dev/null), $(uname -sr)"
note "# lean: $(cd "$PROJ" && lean --version)"
note "# leancc: $("$LEANCC" --version), sha256: $("$LEANCC" selftest | sed 's/^sha256 //')"

# make sure the dependencies and the target build at all, then measure Lake's no-op floor
(cd "$PROJ" && lake build "$TARGET" > "$OUT/prepare.log" 2>&1)
measure stock-noop "$PROJ" lake build "$TARGET"

for i in $(seq 1 "$RUNS"); do
  rm -rf "$PROJ/.lake/build"
  measure "stock-cold-$i" "$PROJ" lake build "$TARGET"

  rm -rf "$PROJ/.lake/build" "$OUT/cache"
  measure "leancc-cold-$i" "$PROJ" env LEANCC_DIR="$OUT/cache" LEANCC_LOG="$OUT/cache-cold-$i.log" "$LEANCC" lake build "$TARGET"

  rm -rf "$PROJ/.lake/build"
  measure "leancc-warm-$i" "$PROJ" env LEANCC_DIR="$OUT/cache" LEANCC_LOG="$OUT/cache-warm-$i.log" "$LEANCC" lake build "$TARGET"
  note "                 $(hitlat "$OUT/cache-warm-$i.log")"
done
note "# cache after cold build: $(stats "$OUT/cache" entries) entries, $(stats "$OUT/cache" cache_bytes) bytes, $(stats "$OUT/cache" miss_located) location-specific"

WT=$(worktree a)
measure worktree-warm "$WT" env LEANCC_DIR="$OUT/cache" LEANCC_LOG="$OUT/cache-wt.log" "$LEANCC" lake build "$TARGET"
note "                 $(hitlat "$OUT/cache-wt.log")  misses=$(awk '$3 == "miss"' "$OUT/cache-wt.log" | wc -l)"
rm -rf "$WT/.lake/build"
measure worktree-again "$WT" env LEANCC_DIR="$OUT/cache" LEANCC_LOG="$OUT/cache-wt2.log" "$LEANCC" lake build "$TARGET"
note "                 $(hitlat "$OUT/cache-wt2.log")  misses=$(awk '$3 == "miss"' "$OUT/cache-wt2.log" | wc -l)"

rm -rf "$PROJ/.lake/build" "$OUT/cache-rel"
measure rel-cold "$PROJ" env LEANCC_RELATIVE_PATHS=1 LEANCC_DIR="$OUT/cache-rel" LEANCC_LOG="$OUT/cache-rel.log" "$LEANCC" lake build "$TARGET"
WT=$(worktree b)
measure rel-worktree "$WT" env LEANCC_RELATIVE_PATHS=1 LEANCC_DIR="$OUT/cache-rel" LEANCC_LOG="$OUT/cache-relwt.log" "$LEANCC" lake build "$TARGET"
note "                 $(hitlat "$OUT/cache-relwt.log")  misses=$(awk '$3 == "miss"' "$OUT/cache-relwt.log" | wc -l)"

for wt in a b; do git -C "$REPO" worktree remove --force "$OUT/wt-$wt" 2>/dev/null || true; done
note "# done $(date -u +%Y-%m-%dT%H:%MZ)"
