import Chain.A

def quad (n : Nat) : Nat := twice (twice n)

theorem quad_eq (n : Nat) : quad n = 4 * n := by
  unfold quad twice; omega

structure Point where
  x : Nat
  y : Nat
  deriving Repr, DecidableEq

def Point.norm1 (p : Point) : Nat := p.x + p.y
