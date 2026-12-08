#!/usr/bin/env bash
# Can a compiler cache skip recompiling dependents after a *proof-only* edit ("ABI early cutoff")
# on stock Lean? See docs/abi-early-cutoff.md for the write-up of the results.
#
#   A.lean  <-  B.lean  <-  C.lean
#
# 1. Build A, B, C with stock Lake; keep B's artifacts ("B built against A v1").
# 2. Change only proof bodies in A (same statements, same definitions); rebuild with stock Lake
#    (the honest result, "v2").
# 3. Put the old B back -- what an ABI-keyed cache would serve -- and recompile only C against
#    (A v2, old B). Check it with `leanchecker --fresh` and compare with the honest rebuild.
#
# Usage: experiments/abi-early-cutoff.sh [TOOLCHAIN...]   (default: v4.35.0 v4.37.0-rc2)
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
set -u

run() {
  local tc=$1 L
  L=$(lean "+$tc" --print-prefix 2>/dev/null) || { echo "== $tc: not installed, skipped"; return; }
  local T; T=$(mktemp -d "${TMPDIR:-/tmp}/leancc-abi.XXXXXX")
  cd "$T" || return
  echo "== $tc ($("$L/bin/lean" --short-version))"
  mkdir -p Demo
  echo "$tc" > lean-toolchain
  printf 'name = "demo"\ndefaultTargets = ["Demo"]\n\n[[lean_lib]]\nname = "Demo"\n' > lakefile.toml
  echo 'import Demo.C' > Demo.lean
  cat > Demo/A.lean <<'EOF'
def double (n : Nat) : Nat := 2 * n
theorem double_add (a b : Nat) : double (a + b) = double a + double b := by
  unfold double; omega
theorem and_intro' (p q : Prop) (hp : p) (hq : q) : p ∧ q := ⟨hp, hq⟩
theorem parity (n : Nat) : n % 2 = 0 ∨ n % 2 = 1 := by
  match h : n % 2 with
  | 0 => exact Or.inl rfl
  | 1 => exact Or.inr rfl
  | k + 2 => omega
EOF
  cat > Demo/B.lean <<'EOF'
import Demo.A
theorem double_twice (a : Nat) : double (a + a) = double a + double a := double_add a a
def eight : Nat := double 4
theorem eight_eq : eight = 8 := by decide
theorem both : True ∧ True := and_intro' True True trivial trivial
theorem parity3 : 3 % 2 = 0 ∨ 3 % 2 = 1 := parity 3
EOF
  cat > Demo/C.lean <<'EOF'
import Demo.B
theorem c1 (x : Nat) : double (x + x) = double x + double x := double_twice x
theorem c2 : (True ∧ True) ∧ eight = 8 := ⟨both, eight_eq⟩
theorem c3 : 3 % 2 = 0 ∨ 3 % 2 = 1 := parity3
#print axioms c1
#print axioms c2
#print axioms c3
EOF
  local OL=.lake/build/lib/lean/Demo IR=.lake/build/ir/Demo
  "$L/bin/lake" build -v > build1.log 2>&1 || { echo "initial build failed"; tail build1.log; return; }
  mkdir -p v1 && cp $OL/A.olean $OL/B.olean $OL/B.ilean $IR/B.c $OL/C.olean v1/
  grep "axioms" build1.log > v1/axioms.txt
  local cmd_c; cmd_c=$(grep -o "LEAN_PATH=[^ ]* [^ ]*/bin/lean [^ ]*/Demo/C.lean .*--json" build1.log | head -1)

  # proof-only edit of A: identical statements and definitions, different proof terms
  cat > Demo/A.lean <<'EOF'
def double (n : Nat) : Nat := 2 * n
theorem double_add (a b : Nat) : double (a + b) = double a + double b := by
  simp only [double, Nat.mul_add]
theorem and_intro' (p q : Prop) (hp : p) (hq : q) : p ∧ q := by
  exact Classical.byContradiction fun h => h ⟨hp, hq⟩
theorem parity (n : Nat) : n % 2 = 0 ∨ n % 2 = 1 := by
  sorry
EOF
  "$L/bin/lake" build -v > build2.log 2>&1 || { echo "rebuild failed"; tail build2.log; return; }
  mkdir -p v2 && cp $OL/A.olean $OL/B.olean $OL/B.ilean $IR/B.c $OL/C.olean v2/
  grep "axioms" build2.log > v2/axioms.txt

  cmp -s v1/A.olean v2/A.olean && echo "  A.olean   unchanged by the proof edit (unexpected)" || echo "  A.olean   changed by the proof-only edit"
  local f
  for f in B.olean B.ilean B.c; do
    if cmp -s v1/$f v2/$f; then echo "  $f   identical whether built against A v1 or A v2"
    else echo "  $f   DIFFERS between 'built against A v1' and 'rebuilt against A v2'"; fi
  done
  python3 - v1/B.olean v2/B.olean <<'EOF'
import re, sys
a, b = (open(p, 'rb').read() for p in sys.argv[1:3])
strs = lambda x: set(m.group().decode() for m in re.finditer(rb'[ -~]{4,}', x))
print("            strings only in the rebuilt B.olean:", sorted(strs(b) - strs(a)))
EOF
  # what an ABI-keyed cache would do: serve the old B, recompile only C
  cp v1/B.olean $OL/B.olean && cp v1/B.ilean $OL/B.ilean && cp v1/B.c $IR/B.c
  eval "env $cmd_c" > c_replay.log 2>&1 && echo "  C         elaborates against (A v2, cached B v1)"
  cmp -s $OL/C.olean v2/C.olean && echo "  C.olean   identical to the honest rebuild" || echo "  C.olean   DIFFERS from the honest rebuild"
  if LEAN_PATH=.lake/build/lib/lean "$L/bin/leanchecker" --fresh Demo.C > check.log 2>&1; then
    echo "  leanchecker --fresh Demo.C on (A v2, cached B v1, C): PASS"
  else
    echo "  leanchecker --fresh Demo.C on (A v2, cached B v1, C): FAIL"; sed 's/^/    /' check.log
  fi
  echo "  #print axioms as an ABI-keyed cache would replay it (C as built against A v1):"
  sed 's/^/    /' v1/axioms.txt
  echo "  #print axioms after an honest rebuild against A v2:"
  sed 's/^/    /' v2/axioms.txt
  cd /; rm -rf "$T"
}

if [ $# -eq 0 ]; then set -- leanprover/lean4:v4.35.0 leanprover/lean4:v4.37.0-rc2; fi
for tc in "$@"; do run "$tc"; done
