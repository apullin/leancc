import Chain.B

-- `unused` trips the unused-variables linter. Lean records the warning, with the source path as
-- given on the command line, in this module's .olean (`Lean.Linter.lintLogExt`).
theorem linted_warn (unused : Nat) (n : Nat) : quad n = 4 * n := quad_eq n
