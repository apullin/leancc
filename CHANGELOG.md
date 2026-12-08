# Changelog

## 0.1.0 (unreleased)

First release.

* `leancc lake ...`: zero-configuration drop-in for Lake (overlay sysroot + `LAKE_OVERRIDE_LEAN`),
  plus a compiler-wrapper mode (`leancc lean ...`, or leancc invoked as `lean`) for other drivers.
* Content-addressed keys: compiler identity, canonical flags, source text, and the contents of
  every artifact referenced by Lake's `--setup` file, so worktrees at different paths share entries.
* Generic capture of every file the compiler writes next to its outputs, including the module
  system's `.olean.server`, `.olean.private`, `.ir` and `.ir.sig`.
* Detection of location-specific artifacts (persisted linter warnings embed the source path).
  Such entries are keyed by location; `LEANCC_RELATIVE_PATHS=1` makes them shareable.
* Per-key `flock` coalescing of concurrent identical compiles; atomic publication and delivery;
  exact replay of stdout/stderr.
* Shared lock-free digest memo, with parallel validation and cross-process-serialised first-time
  hashing of large import sets.
* `stats`, `zero-stats`, `gc` (LRU, plus automatic background eviction above `LEANCC_MAX_SIZE`),
  `clean`, `env`, `hash`.
* End-to-end test suite against Lean v4.35.0 and v4.37.0-rc2; benchmark and early-cutoff
  experiment scripts.
