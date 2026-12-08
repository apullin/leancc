# leancc

**A content-addressed compiler cache for Lean 4.** ccache/sccache for `lake build`.

```sh
leancc lake build        # instead of: lake build
```

leancc sits between Lake and `lean`. Every module build is keyed by a SHA-256 of everything that
can influence its output: the compiler, the flags, the source text, and the *contents* (not the
paths) of every imported `.olean`. The artifacts go into a shared cache. When the same compile
comes up again, after `lake clean`, on another branch, in a second `git worktree`, or in four CI
jobs at once, leancc restores the artifacts in milliseconds instead of running the elaborator. The
output is byte-for-byte what `lean` would have written.

Measured on a 59-module slice of a Mathlib-based project
([lsernau/grh-lean](https://github.com/lsernau/grh-lean), Lean v4.35.0, 32-core Threadripper; each
module imports 45,213 Mathlib artifacts). Means of three runs; details in
[BENCHMARKS.md](BENCHMARKS.md).

| | wall | vs stock cold |
|---|---:|---:|
| stock `lake build`, cold | 204.5 s | 1× |
| `leancc lake build`, cold (empty cache) | 205.4 s | +0.43% |
| `leancc lake build` after `lake clean` | **6.0 s** | **34×** |
| `leancc lake build` in a fresh `git worktree` (`LEANCC_RELATIVE_PATHS=1`) | **7.7 s** | **27×** |
| per-module cache hit | 18 ms (0.45 ms on a small project) | vs 1–60 s to compile |

The worktree row uses `LEANCC_RELATIVE_PATHS=1`. In the default, strictly bit-exact mode, the 10
modules whose `.olean` embeds an absolute source path (persisted linter warnings, see
[Correctness](#correctness)) recompile once per new worktree, along with everything that imports
them. That first build took 148.9 s; later builds in that worktree hit 100%.

## Why

Lake's rebuild logic lives in each checkout's `.lake/build`. `lake clean`, a fresh worktree, a
switch to an old branch, or a CI runner with an empty build directory all start over, even when
the identical compile ran a minute ago one directory away. On a Mathlib-based project that means
minutes to hours of recompiling modules that have already been compiled.
(`lake exe cache get` covers Mathlib itself, for the commits Mathlib's CI publishes.)

leancc makes those compiles free. It needs no lakefile changes and no changes to Lean or Lake, and
it leaves `.lake/build` laid out exactly as stock Lake would.

Recent Lake versions also ship an opt-in local artifact cache (`enableArtifactCache` /
`LAKE_ARTIFACT_CACHE`), configured per package, which stores supported artifacts in the cache
instead of their usual place in the build directory. leancc works one level lower, at the
compiler boundary. It needs no Lake configuration and leaves `.lake/build` as stock Lake writes it.
It coalesces identical compiles across concurrent processes, and it serves any build driver that
invokes `lean` the way Lake does.

## Quick start

```sh
git clone https://github.com/apullin/leancc && cd leancc
make && sudo make install        # or: make install PREFIX=$HOME/.local

cd ~/my-lean-project
leancc lake build                # fills the cache
lake clean && leancc lake build  # every module comes back from the cache
leancc stats
```

`make` builds `bin/leancc` in under half a second. It is dependency-free C11 and needs only a C compiler
and POSIX threads. Lean toolchains come from [elan](https://github.com/leanprover/elan) as usual.
leancc resolves the project's `lean-toolchain` the same way elan does, and `leancc lake +v4.35.0
build` works too.

## How it works

* **Drop-in.** `leancc lake` builds a tiny overlay sysroot (symlinks to the real toolchain, with
  `bin/lean` pointing at leancc) and runs the toolchain's own `lake` with `LAKE_OVERRIDE_LEAN=1
  LEAN_SYSROOT=<overlay>`. Lake then calls leancc for every module. Lake identifies the compiler in
  its traces by `lean --githash`, which passes through unchanged, so stock `lake build` and
  `leancc lake build` share a build directory without triggering rebuilds.
* **Worktree-independent keys.** Lake passes `lean` a `--setup` JSON file listing the absolute
  path of every transitively imported artifact. leancc replaces each path with the file's SHA-256,
  ignores the JSON layout, and makes `LEAN_PATH` relative to the workspace. Two checkouts at
  `/src/a` and `/tmp/b` therefore produce the same keys and share entries. File digests are
  memoised in a lock-free, `mmap`'ed table keyed by inode, size, mtime and ctime, so a hit costs
  one `stat` per import, even for a module that imports thousands of Mathlib files.
* **Thundering-herd coalescing.** A miss takes a per-key `flock`. If eight worktrees or CI jobs
  need the same uncached module at the same moment, one runs `lean` and the other seven wait and
  then take the hit. If that compile fails, the waiters compile on their own instead of queueing.
* **Atomic delivery.** `lean` runs with its outputs redirected into a private staging directory,
  which captures every file it writes, including the module system's `.olean.server`,
  `.olean.private`, `.ir` and `.ir.sig`. The directory becomes the cache entry with one
  `rename(2)`. Hits are copied (`copy_file_range`, so reflinks where the filesystem supports them)
  to a temporary sibling and renamed into place, so a hard-linked or `mmap`'ed `.olean` is never
  modified in place. stdout and stderr are replayed exactly, `--json` diagnostics included.

Details, including the exact key derivation, are in [docs/DESIGN.md](docs/DESIGN.md).

## Correctness

* **Bit-exact.** A hit produces exactly the bytes the compiler would have produced. `make test`
  checks this on Lean v4.35.0 and v4.37.0-rc2 by comparing every artifact with stock `lake build`
  (`cmp`) across cold, warm, cross-worktree, concurrent and edited builds, and by running
  `leanchecker` and `leanchecker --fresh` on the restored environment.
* **Location-specific artifacts.** Lean writes linter warnings, together with the absolute source
  path, into the module's `.olean` (`lintLogExt`, read by `lake lint`). leancc detects such
  artifacts and keys them by location as well. They still hit within one checkout, but compile
  once per worktree. Set `LEANCC_RELATIVE_PATHS=1` to have leancc pass Lean workspace-relative
  source paths instead; every worktree then shares every entry, and the persisted names become
  relative.
* **Only successful compiles are cached.** Failures are passed through unchanged and recompiled
  every time.
* **Hermetic elaboration is assumed**, as Lake assumes it: a compile's output is determined by its
  inputs. Sources that visibly do I/O (`#eval`, `run_cmd`, `run_elab`, `run_meta`, `include_str`,
  `include_bytes`) are compiled without the cache unless `LEANCC_CACHE_UNSAFE_IO=1`.
* **No early cutoff.** An interface-keyed mode, which would reuse dependents after a proof-only
  edit, was prototyped and rejected. On stock Lean, `.olean` files carry each declaration's
  transitive axiom set, so reused dependents would hide a new `sorry` from downstream
  `#print axioms` even though `leanchecker --fresh` passes. See
  [docs/abi-early-cutoff.md](docs/abi-early-cutoff.md).

## Usage

| command | |
|---|---|
| `leancc lake [+toolchain] ARGS...` | run Lake with every module build going through the cache |
| `leancc stats [--raw]` | hits, misses, hit rate, compile time saved, average hit latency, cache size |
| `leancc zero-stats` | reset the counters |
| `leancc gc [--max-size SIZE]` | evict least-recently-used entries down to SIZE (e.g. `10G`) |
| `leancc clean` | remove every entry |
| `leancc env [+toolchain]` | print `export` lines that route plain `lake` (or an editor) through the cache |
| `leancc lean ARGS...` | compiler-wrapper mode for other build drivers; same as invoking leancc as `lean` |
| `leancc hash FILE...` | the content digests leancc uses (debugging aid) |

| environment | default | |
|---|---|---|
| `LEANCC_DIR` | `~/.cache/leancc` | cache location (`~/Library/Caches/leancc` on macOS) |
| `LEANCC_MAX_SIZE` | `20G` | size limit; when exceeded, a background `gc` trims the cache to 80% |
| `LEANCC_RELATIVE_PATHS` | off | pass Lean workspace-relative source paths so that every artifact is shareable |
| `LEANCC_DISABLE` | off | pass everything straight to `lean` |
| `LEANCC_READONLY` | off | use the cache, never write to it (e.g. for untrusted CI jobs) |
| `LEANCC_RECACHE` | off | ignore existing entries, recompile and overwrite |
| `LEANCC_VERIFY` | off | re-hash cached artifacts before every hit |
| `LEANCC_CACHE_UNSAFE_IO` | off | also cache sources that use `#eval`, `include_str`, ... |
| `LEANCC_LOG` | unset | append one line per decision (hit/miss/bypass, key, module, time) to a file |
| `LEANCC_DEBUG_KEY` | off | print every field that goes into a key to stderr ("why did this miss?") |
| `LEANCC_THREADS` | `16` | threads used to validate and hash a module's imports (capped at the CPU count) |

## Compatibility

* Lean toolchains whose Lake passes `--setup` (about v4.22 onward) are cached. Tested on v4.35.0 and
  v4.37.0-rc2, including the module system (`module`, `public import`). Older toolchains run
  through leancc unchanged and are reported as bypassed.
* Linux, tested on x86-64. The code is POSIX C11 with small macOS-specific paths
  (`_NSGetExecutablePath`, `st_mtimespec`), but it has not been built or tested on macOS yet.
  x86-64 hosts with SHA extensions use them for hashing.
* Not wrapped: `leanir` (opt-in `compiler.postponeCompile`) and the C compiler Lake uses for
  native `.o` files. For the latter, point `LEAN_CC` at ccache.

## Development

```sh
make             # bin/leancc
make test        # self-test plus end-to-end suite on every installed toolchain it knows about
bench/bench.sh PROJECT TARGET   # stock vs leancc: cold, warm, fresh worktree
experiments/abi-early-cutoff.sh # the early-cutoff investigation
```

`tests/run_tests.sh` drives real Lake builds of the fixtures in `tests/fixtures/` with throwaway
cache directories. Toolchains default to `leanprover/lean4:v4.35.0` and `v4.37.0-rc2`; override
with `LEANCC_TEST_TOOLCHAINS`.

## License

Dual-licensed under [Apache-2.0](LICENSE-APACHE) or [MIT](LICENSE-MIT), at your option, like the
Lean 4 ecosystem.
