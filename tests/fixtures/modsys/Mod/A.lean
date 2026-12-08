module

/-! A `module` file: Lean writes `.olean`, `.olean.server`, `.olean.private`, `.ir` and `.ir.sig`. -/

@[expose] public def base : Nat := 40

public def opaqueBase : Nat := base + 1

public theorem opaqueBase_pos : 0 < opaqueBase := by decide

/-- Private: only visible in `A.olean.private`. The tests edit its body. -/
def secret : Nat := 7

theorem secret_ok : secret + base = 47 := by decide

/-- Public, but its body (which uses `secret`) is not exposed. -/
public def usesSecret : Nat := secret + 1
