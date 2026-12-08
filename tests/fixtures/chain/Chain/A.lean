import Chain.Base

/-- The invalidation tests edit this definition. -/
def twice (n : Nat) : Nat := 2 * n

def magic : Nat := 21

theorem twice_magic : twice magic = 42 := by decide

theorem twice_add (a b : Nat) : twice (a + b) = twice a + twice b := by
  unfold twice; omega
