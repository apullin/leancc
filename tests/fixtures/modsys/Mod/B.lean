module

public import Mod.A

@[expose] public def b : Nat := base + 2

public theorem b_eq : b = 42 := rfl

public theorem uses_opaque : 0 < opaqueBase := opaqueBase_pos
