#!/usr/bin/env bash
# leancc end-to-end test suite: builds real Lean projects through the cache and compares every
# artifact bit for bit against stock `lake build`.
#
# Usage: tests/run_tests.sh [TOOLCHAIN...]
#   TOOLCHAIN defaults to $LEANCC_TEST_TOOLCHAINS or
#   "leanprover/lean4:v4.35.0 leanprover/lean4:v4.37.0-rc2" (elan toolchain names).
#   Toolchains that are not installed are skipped unless LEANCC_TEST_REQUIRE=1.
#   LEANCC_TEST_KEEP=1 keeps the scratch directory for inspection.
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
set -uo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
LEANCC="$ROOT/bin/leancc"
FIX="$ROOT/tests/fixtures"
[ -x "$LEANCC" ] || { echo "error: build leancc first (make)" >&2; exit 2; }
command -v lake >/dev/null && command -v lean >/dev/null || { echo "error: lean/lake (elan) not on PATH" >&2; exit 2; }

if [ $# -gt 0 ]; then TOOLCHAINS=("$@"); else
  read -r -a TOOLCHAINS <<< "${LEANCC_TEST_TOOLCHAINS:-leanprover/lean4:v4.35.0 leanprover/lean4:v4.37.0-rc2}"
fi

WORK=$(mktemp -d "${TMPDIR:-/tmp}/leancc-test.XXXXXX")
cleanup() { if [ "${LEANCC_TEST_KEEP:-0}" = 1 ]; then echo "scratch directory kept: $WORK"; else rm -rf "$WORK"; fi; }
trap cleanup EXIT
unset LEANCC_DISABLE LEANCC_READONLY LEANCC_RECACHE LEANCC_VERIFY LEANCC_CACHE_UNSAFE_IO LEANCC_REAL_LEAN LEANCC_MAX_SIZE

if [ -t 1 ]; then G=$'\033[32m' R=$'\033[31m' Y=$'\033[33m' B=$'\033[1m' N=$'\033[0m'; else G= R= Y= B= N=; fi
PASS=0 FAIL=0 SKIP=0
pass() { PASS=$((PASS + 1)); echo "  ${G}PASS${N} $*"; }
fail() { FAIL=$((FAIL + 1)); echo "  ${R}FAIL${N} $*"; }
skip() { SKIP=$((SKIP + 1)); echo "  ${Y}SKIP${N} $*"; }
check() { local what=$1; shift; if "$@"; then pass "$what"; else fail "$what"; fi; }

GIT=(git -c user.name=leancc-test -c user.email=test@example.invalid -c init.defaultBranch=main -c advice.detachedHead=false)

# ------------------------------------------------------------------------------------ helpers

use_cache() { export LEANCC_DIR="$T/cache-$1" LEANCC_LOG="$T/cache-$1.log"; }
stat_of() { "$LEANCC" stats --raw | awk -v k="$1" '$1 == k { print $2 }'; }
declare -A SNAP
snapshot() { local k v; SNAP=(); while read -r k v; do SNAP[$k]=$v; done < <("$LEANCC" stats --raw); }
delta() { echo $(( $(stat_of "$1") - ${SNAP[$1]:-0} )); }
expect_delta() { # expect_delta "what" key value [key value ...]
  local what=$1 ok=1 msg=""; shift
  while [ $# -gt 0 ]; do
    local got; got=$(delta "$1")
    msg+=" $1=$got"
    [ "$got" = "$2" ] || { ok=0; msg+="(want $2)"; }
    shift 2
  done
  if [ $ok = 1 ]; then pass "$what:$msg"; else fail "$what:$msg"; fi
}

mkproj() { # mkproj FIXTURE DEST
  mkdir -p "$(dirname "$2")"
  cp -R "$FIX/$1" "$2"
  echo "$TC" > "$2/lean-toolchain"
  printf '/.lake\n/lake-manifest.json\n' > "$2/.gitignore"
}
gitify() { (cd "$1" && "${GIT[@]}" init -q && "${GIT[@]}" add -A && "${GIT[@]}" commit -qm fixture); }
worktree() { (cd "$1" && "${GIT[@]}" worktree add -q --detach "$2"); }

LOGN=0
lbuild() { # lbuild DIR [lake build args]: build through leancc
  local dir=$1; shift; LOGN=$((LOGN + 1)); LAST_LOG="$T/logs/$LOGN-leancc-$(basename "$dir").log"
  (cd "$dir" && "$LEANCC" lake build "$@") > "$LAST_LOG" 2>&1
  local rc=$?; [ $rc = 0 ] || { echo "    build failed in $dir (log: $LAST_LOG)"; tail -15 "$LAST_LOG" | sed 's/^/    | /'; }
  return $rc
}
sbuild() { # sbuild DIR: stock lake build (the reference)
  local dir=$1; shift; LOGN=$((LOGN + 1)); LAST_LOG="$T/logs/$LOGN-stock-$(basename "$dir").log"
  (cd "$dir" && env -u LEANCC_DIR -u LEANCC_LOG lake build "$@") > "$LAST_LOG" 2>&1
  local rc=$?; [ $rc = 0 ] || { echo "    stock build failed in $dir"; tail -15 "$LAST_LOG" | sed 's/^/    | /'; }
  return $rc
}
artifacts() { # artifacts BUILD_DIR
  (cd "$1" 2>/dev/null && find . -type f \( -name '*.olean' -o -name '*.olean.server' \
    -o -name '*.olean.private' -o -name '*.ilean' -o -name '*.c' -o -name '*.ir' -o -name '*.ir.sig' \) | LC_ALL=C sort)
}
same_artifacts() { # same_artifacts REF_BUILD_DIR BUILD_DIR: identical file sets and bytes
  local a=$1 b=$2 bad=0 n=0 f
  if [ "$(artifacts "$a")" != "$(artifacts "$b")" ]; then
    echo "    artifact sets differ:"; diff <(artifacts "$a") <(artifacts "$b") | head -10 | sed 's/^/    | /'; return 1
  fi
  while read -r f; do
    n=$((n + 1)); cmp -s "$a/$f" "$b/$f" || { echo "    differs: $f"; bad=1; }
  done < <(artifacts "$a")
  [ $n -gt 0 ] || { echo "    no artifacts found"; return 1; }
  ARTIFACTS=$n
  return $bad
}
bitexact() { # bitexact "what" REF_PROJECT PROJECT  (or REF may be a saved build directory)
  local ref=$2; [ -d "$ref/.lake/build" ] && ref="$ref/.lake/build"
  if same_artifacts "$ref" "$3/.lake/build"; then pass "$1: $ARTIFACTS artifacts bit-for-bit identical to stock"; else fail "$1"; fi
}
stock_here() { # stock_here DIR SAVE [TARGET]: stock build at DIR's own path, artifacts saved to SAVE, then cleaned
  local dir=$1 save=$2; shift 2
  (cd "$dir" && lake clean) && sbuild "$dir" "$@" && rm -rf "$save" && cp -R "$dir/.lake/build" "$save" && (cd "$dir" && lake clean)
}
compiles_per_module() { awk '$3 == "miss" { print $5 }' "$LEANCC_LOG" | sort | uniq -c | awk '{ print $2 "=" $1 }' | tr '\n' ' '; }
leanchecker_ok() { # leanchecker_ok DIR ARGS...
  local dir=$1; shift
  (cd "$dir" && lake env "$TCDIR/bin/leanchecker" "$@") > "$T/logs/leanchecker.log" 2>&1 \
    || { tail -5 "$T/logs/leanchecker.log" | sed 's/^/    | /'; return 1; }
}

# ------------------------------------------------------------------------------------- suite

run_suite() {
  TC=$1
  TCDIR=$(cd "$WORK" && lean "+$TC" --print-prefix 2>/dev/null) || TCDIR=
  echo "${B}== $TC${N}"
  if [ -z "$TCDIR" ] || [ ! -x "$TCDIR/bin/lean" ]; then
    if [ "${LEANCC_TEST_REQUIRE:-0}" = 1 ]; then fail "toolchain $TC is not installed"; else skip "toolchain $TC is not installed (elan toolchain install $TC)"; fi
    return
  fi
  T="$WORK/$(echo "$TC" | tr -c 'A-Za-z0-9.\n-' '_')"
  mkdir -p "$T/logs"
  local CACHED=6 # Chain.Base, .A, .B, .C, .D and the root Chain; Chain.Eval uses #eval (bypassed)

  echo "${B}-- 1. cold build, lake clean, warm build: bit-exact artifacts + leanchecker${N}"
  mkproj chain "$T/ref" && sbuild "$T/ref" || { fail "stock reference build"; return; }
  use_cache main
  mkproj chain "$T/wt_a" && gitify "$T/wt_a"
  snapshot
  if lbuild "$T/wt_a"; then pass "cold leancc lake build"; else fail "cold leancc lake build"; return; fi
  expect_delta "cold build populates the cache" miss $CACHED hit 0 bypass_io 1 compile_error 0
  bitexact "cold build" "$T/ref" "$T/wt_a"
  (cd "$T/wt_a" && lake clean)
  snapshot
  check "warm leancc lake build after lake clean" lbuild "$T/wt_a"
  expect_delta "warm build is served from the cache" hit $CACHED miss 0
  bitexact "warm build" "$T/ref" "$T/wt_a"
  check "#check output replayed on hit" grep -q "quad_eq (n : Nat) : quad n = 4 \* n" "$LAST_LOG"
  check "leanchecker accepts every module" leanchecker_ok "$T/wt_a" Chain
  check "leanchecker --fresh accepts the whole environment" leanchecker_ok "$T/wt_a" --fresh Chain

  echo "${B}-- 1b. location-specific artifacts (persisted linter warnings embed the source path)${N}"
  stock_here "$T/wt_a" "$T/wt_a.stock" Linted
  snapshot
  check "leancc lake build Linted" lbuild "$T/wt_a" Linted
  expect_delta "Chain.{Base,A,B} served from the cache, Linted + Linted.User compiled" hit 3 miss 2 miss_located 1
  bitexact "Linted (cold)" "$T/wt_a.stock" "$T/wt_a"
  (cd "$T/wt_a" && lake clean)
  snapshot
  check "warm leancc lake build Linted" lbuild "$T/wt_a" Linted
  expect_delta "same worktree: location-specific entries hit" hit 5 miss 0
  bitexact "Linted (warm)" "$T/wt_a.stock" "$T/wt_a"
  check "linter warning replayed on hit" grep -q "Variable name \`unused\` is not explicitly referenced" "$LAST_LOG"

  echo "${B}-- 2. cross-worktree sharing (different absolute paths)${N}"
  local WB="$T/elsewhere/much/deeper/wt_b"
  worktree "$T/wt_a" "$WB"
  snapshot
  check "leancc lake build in a fresh git worktree" lbuild "$WB"
  expect_delta "fresh worktree: 100% hit rate" hit $CACHED miss 0
  bitexact "fresh worktree" "$T/ref" "$WB"
  stock_here "$WB" "$T/wt_b.stock" Linted
  snapshot
  check "leancc lake build Linted in the second worktree" lbuild "$WB" Linted
  expect_delta "location-specific Linted (and its dependent) recompile once per worktree" hit 3 miss 2
  bitexact "Linted in the second worktree (vs stock at that path)" "$T/wt_b.stock" "$WB"

  echo "${B}-- 2b. LEANCC_RELATIVE_PATHS=1: share even location-specific modules${N}"
  use_cache relative
  worktree "$T/wt_a" "$T/rel/one/r1"
  worktree "$T/wt_a" "$T/rel/other/place/r2"
  export LEANCC_RELATIVE_PATHS=1
  lbuild "$T/rel/one/r1" Chain Linted > /dev/null
  snapshot
  check "relative-paths build in another worktree" lbuild "$T/rel/other/place/r2" Chain Linted
  expect_delta "every module, including Linted, is shared across worktrees" hit $((CACHED + 2)) miss 0
  if same_artifacts "$T/rel/one/r1/.lake/build" "$T/rel/other/place/r2/.lake/build"; then
    pass "worktrees hold identical artifacts ($ARTIFACTS files)"; else fail "worktrees hold identical artifacts"; fi
  unset LEANCC_RELATIVE_PATHS

  echo "${B}-- 3. thundering herd: 4 concurrent cold builds${N}"
  use_cache herd
  local i pids=() rcs=0
  for i in 1 2 3 4; do worktree "$T/wt_a" "$T/herd/h$i"; done
  for i in 1 2 3 4; do (cd "$T/herd/h$i" && "$LEANCC" lake build > "$T/logs/herd-$i.log" 2>&1) & pids+=($!); done
  for i in "${pids[@]}"; do wait "$i" || rcs=$((rcs + 1)); done
  check "all 4 concurrent builds succeed" test $rcs = 0
  local per; per=$(compiles_per_module)
  echo "    real compiles per module: $per"
  check "the real compiler ran exactly once per module" \
    test "$(awk '$3 == "miss"' "$LEANCC_LOG" | wc -l)" = $CACHED -a -z "$(compiles_per_module | tr ' ' '\n' | grep -v '=1$' | grep . || true)"
  local hits coal; hits=$(( $(stat_of hit) + $(stat_of hit_coalesced) )); coal=$(stat_of hit_coalesced)
  check "the other 3 builds were served from the cache ($hits hits, $coal after waiting on a running compile)" test "$hits" = $((3 * CACHED))
  check "at least one build waited for a concurrent compile (coalescing exercised)" test "$coal" -ge 1
  for i in 1 2 3 4; do bitexact "herd build $i" "$T/ref" "$T/herd/h$i"; done

  echo "${B}-- 4. invalidation: definition, proof and -D flag edits${N}"
  use_cache main
  (cd "$T/wt_a" && lake clean) && lbuild "$T/wt_a" > /dev/null # only the default target from here on
  sed -i.bak 's/^def twice (n : Nat) : Nat := 2 \* n$/def twice (n : Nat) : Nat := n + n/' "$T/wt_a/Chain/A.lean"
  check "edit applied" grep -q 'n + n' "$T/wt_a/Chain/A.lean"
  cp "$T/wt_a/Chain/A.lean" "$T/ref/Chain/A.lean" && sbuild "$T/ref"
  snapshot; lbuild "$T/wt_a"
  expect_delta "definition edit recompiles A and everything downstream" miss 5 hit 0
  bitexact "after definition edit" "$T/ref" "$T/wt_a"
  (cd "$T/wt_a" && git checkout -q -- Chain/A.lean) && cp "$T/wt_a/Chain/A.lean" "$T/ref/Chain/A.lean" && sbuild "$T/ref"
  snapshot; lbuild "$T/wt_a"
  expect_delta "reverting the edit is served from the cache" hit 5 miss 0
  bitexact "after revert" "$T/ref" "$T/wt_a"
  sed -i.bak 's/^  unfold twice; omega$/  simp only [twice, Nat.mul_add]/' "$T/wt_a/Chain/A.lean"
  check "proof edit applied" grep -q 'Nat.mul_add' "$T/wt_a/Chain/A.lean"
  cp "$T/wt_a/Chain/A.lean" "$T/ref/Chain/A.lean" && sbuild "$T/ref"
  snapshot; lbuild "$T/wt_a"
  expect_delta "proof-only edit: A.olean changes, so dependents are recompiled (bit-exact semantics)" miss 5 hit 0
  bitexact "after proof edit" "$T/ref" "$T/wt_a"
  (cd "$T/wt_a" && git checkout -q -- Chain/A.lean) && cp "$T/wt_a/Chain/A.lean" "$T/ref/Chain/A.lean" && sbuild "$T/ref"
  lbuild "$T/wt_a" > /dev/null
  printf 'moreLeanArgs = ["-DmaxRecDepth=1000"]\n' | cat - "$T/wt_a/lakefile.toml" > "$T/lf" && mv "$T/lf" "$T/wt_a/lakefile.toml"
  cp "$T/wt_a/lakefile.toml" "$T/ref/lakefile.toml" && sbuild "$T/ref"
  snapshot; lbuild "$T/wt_a"
  expect_delta "a new -D option misses for every module" miss $CACHED hit 0
  bitexact "with -D option" "$T/ref" "$T/wt_a"
  (cd "$T/wt_a" && git checkout -q -- lakefile.toml) && cp "$T/wt_a/lakefile.toml" "$T/ref/lakefile.toml" && sbuild "$T/ref"
  snapshot; lbuild "$T/wt_a"
  expect_delta "dropping the -D option again hits" hit $CACHED miss 0
  bitexact "without -D option" "$T/ref" "$T/wt_a"

  echo "${B}-- 5. module system (module / public import): .olean.server, .olean.private, .ir, .ir.sig${N}"
  use_cache modsys
  mkproj modsys "$T/mref" && sbuild "$T/mref" || fail "stock module-system build"
  mkproj modsys "$T/mod"
  snapshot
  check "cold build of a module-system project" lbuild "$T/mod"
  expect_delta "cold module-system build" miss 3 hit 0
  local f ok=1
  for f in A.olean A.olean.server A.olean.private A.ir A.ir.sig A.ilean; do
    [ -f "$T/mod/.lake/build/lib/lean/Mod/$f" ] || { ok=0; echo "    missing $f"; }
  done
  check "all module-system artifacts written" test $ok = 1
  bitexact "module-system cold build" "$T/mref" "$T/mod"
  (cd "$T/mod" && lake clean)
  snapshot
  check "warm module-system build" lbuild "$T/mod"
  expect_delta "module-system artifacts restored from the cache" hit 3 miss 0
  bitexact "module-system warm build" "$T/mref" "$T/mod"
  check "leanchecker --fresh accepts the module-system environment" leanchecker_ok "$T/mod" --fresh Mod
  sed -i.bak 's/^def secret : Nat := 7$/def secret : Nat := 3 + 4/' "$T/mod/Mod/A.lean"
  cp "$T/mod/Mod/A.lean" "$T/mref/Mod/A.lean" && sbuild "$T/mref"
  snapshot; lbuild "$T/mod"
  echo "    private edit in Mod.A: $(delta miss) recompiled, $(delta hit) served from the cache"
  bitexact "after private edit" "$T/mref" "$T/mod"

  echo "${B}-- 6. leancc gc: least-recently-used eviction${N}"
  use_cache gc
  mkproj chain "$T/gc"
  lbuild "$T/gc" > /dev/null
  check "6 entries after a cold build" test "$(stat_of entries)" = $CACHED
  sleep 1
  (cd "$T/gc" && lake clean)
  lbuild "$T/gc" Chain.A > /dev/null # touches the entries of Chain.Base and Chain.A
  local keep=0 key
  for key in $(awk '$3 == "hit" && ($5 == "Chain.A" || $5 == "Chain.Base") { print $4 }' "$LEANCC_LOG" | sort -u); do
    local dir; dir=$(echo "$LEANCC_DIR"/v1/objects/"${key:0:2}"/"$key"*)
    keep=$((keep + $(du -sk "$dir" | cut -f1) * 1024)) # KiB, rounded up: >= leancc's own accounting
  done
  "$LEANCC" gc --max-size "$keep" > "$T/logs/gc.log"
  check "gc down to the two most recently used entries ($(cat "$T/logs/gc.log" | sed 's/^leancc: //'))" test "$(stat_of entries)" = 2
  (cd "$T/gc" && lake clean)
  snapshot; lbuild "$T/gc"
  expect_delta "recently used entries survived, the others were evicted" hit 2 miss 4
  use_cache autogc
  mkproj chain "$T/agc"
  LEANCC_MAX_SIZE=64K lbuild "$T/agc" > /dev/null
  local waited=0
  while [ "$(LEANCC_MAX_SIZE=64K stat_of cache_bytes)" -gt 65536 ] && [ $waited -lt 50 ]; do sleep 0.2; waited=$((waited + 1)); done
  check "exceeding LEANCC_MAX_SIZE triggers background eviction ($(stat_of cache_bytes) bytes left, limit 65536)" \
    test "$(stat_of cache_bytes)" -le 65536

  echo "${B}-- 7. pass-through, exact output replay, failures${N}"
  use_cache main
  lbuild "$T/wt_a" Chain Linted > /dev/null # (re)creates the .setup.json files used below
  local envs; envs=$(cd "$T/wt_a" && "$LEANCC" env)
  local olean; olean=$(eval "$envs"; echo "$LEAN")
  check "--version passes through unchanged" test "$("$olean" --version)" = "$("$TCDIR/bin/lean" --version)"
  check "--githash passes through unchanged" test "$("$olean" --githash)" = "$("$TCDIR/bin/lean" --githash)"
  check "--print-prefix passes through unchanged" test "$("$olean" --print-prefix)" = "$("$TCDIR/bin/lean" --print-prefix)"
  local W="$T/wt_a" O="$T/direct"
  mkdir -p "$O"
  local args=("$W/Chain/C.lean" -o "$O/C.olean" -i "$O/C.ilean" -c "$O/C.c" --setup "$W/.lake/build/ir/Chain/C.setup.json" --json)
  (cd "$W" && LEAN_PATH="$W/.lake/build/lib/lean" "$TCDIR/bin/lean" "${args[@]}" > "$O/stock.out" 2> "$O/stock.err")
  use_cache direct
  snapshot
  (cd "$W" && LEAN_PATH="$W/.lake/build/lib/lean" LEANCC_REAL_LEAN="$TCDIR/bin/lean" "$LEANCC" lean "${args[@]}" > "$O/miss.out" 2> "$O/miss.err")
  (cd "$W" && LEAN_PATH="$W/.lake/build/lib/lean" LEANCC_REAL_LEAN="$TCDIR/bin/lean" "$LEANCC" lean "${args[@]}" > "$O/hit.out" 2> "$O/hit.err")
  expect_delta "direct mode (leancc lean ...): miss then hit" miss 1 hit 1
  check "stdout (--json diagnostics) identical: stock, miss, hit" \
    bash -c "cmp -s '$O/stock.out' '$O/miss.out' && cmp -s '$O/stock.out' '$O/hit.out' && test -s '$O/hit.out'"
  check "stderr identical: stock, miss, hit" bash -c "cmp -s '$O/stock.err' '$O/miss.err' && cmp -s '$O/stock.err' '$O/hit.err'"
  local largs=("$W/Linted.lean" -o "$O/Linted.olean" -i "$O/Linted.ilean" --setup "$W/.lake/build/ir/Linted.setup.json" --json)
  (cd "$W" && LEAN_PATH="$W/.lake/build/lib/lean" "$TCDIR/bin/lean" "${largs[@]}" > "$O/lstock.out" 2>&1; cp "$O/Linted.olean" "$O/Linted.stock.olean")
  for src in miss hit; do (cd "$W" && LEAN_PATH="$W/.lake/build/lib/lean" LEANCC_REAL_LEAN="$TCDIR/bin/lean" "$LEANCC" lean "${largs[@]}" > "$O/l$src.out" 2>&1); done
  check "linter warning (--json) and location-specific .olean replayed exactly" \
    bash -c "cmp -s '$O/lstock.out' '$O/lmiss.out' && cmp -s '$O/lstock.out' '$O/lhit.out' && cmp -s '$O/Linted.stock.olean' '$O/Linted.olean' && grep -q unused '$O/lhit.out'"
  # compile errors are passed through and never cached
  printf 'import Chain.A\ntheorem broken : twice 1 = 3 := by decide\n' > "$W/Chain/Broken.lean"
  sed 's/"Chain.C"/"Chain.Broken"/' "$W/.lake/build/ir/Chain/C.setup.json" > "$O/broken.setup.json"
  local bargs=("$W/Chain/Broken.lean" -o "$O/Broken.olean" --setup "$O/broken.setup.json" --json) src rc1 rc2
  (cd "$W" && LEAN_PATH="$W/.lake/build/lib/lean" "$TCDIR/bin/lean" "${bargs[@]}" > "$O/bstock.out" 2>&1); rc1=$?
  snapshot
  for src in 1 2; do (cd "$W" && LEAN_PATH="$W/.lake/build/lib/lean" LEANCC_REAL_LEAN="$TCDIR/bin/lean" "$LEANCC" lean "${bargs[@]}" > "$O/bcc$src.out" 2>&1); rc2=$?; done
  check "failing compile: same exit code ($rc2) and output as stock" bash -c "test $rc1 = $rc2 && test $rc2 != 0 && cmp -s '$O/bstock.out' '$O/bcc2.out'"
  expect_delta "failures are never cached" compile_error 2 miss 0 hit 0
  rm -f "$W/Chain/Broken.lean"
  snapshot
  (cd "$W" && LEANCC_DISABLE=1 LEAN_PATH="$W/.lake/build/lib/lean" LEANCC_REAL_LEAN="$TCDIR/bin/lean" "$LEANCC" lean "${args[@]}" > /dev/null 2>&1)
  expect_delta "LEANCC_DISABLE=1 bypasses the cache entirely" hit 0 miss 0
}

echo "${B}leancc test suite${N} ($("$LEANCC" --version), sha256: $("$LEANCC" selftest | sed 's/^sha256 //'))"
for tc in "${TOOLCHAINS[@]}"; do run_suite "$tc"; done
echo
echo "${B}summary:${N} ${G}$PASS passed${N}, ${R}$FAIL failed${N}, ${Y}$SKIP skipped${N}"
[ $FAIL = 0 ]
