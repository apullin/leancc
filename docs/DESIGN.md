# leancc design

leancc sits between Lake and the `lean` executable. Every `lean` invocation goes through it.
Invocations that are not module builds are `exec`'d unchanged. Module builds are answered from a
content-addressed store when an identical compile has been seen before, on any worktree.

```
lake build ──> <overlay>/bin/lean = leancc ──hit──> copy outputs, replay messages   (~0.3-1 ms)
                                           └─miss─> real lean (outputs staged) ──> store, deliver
```

## 1. Getting between Lake and Lean

When `lake` sits next to `lean` (every elan toolchain), Lake runs `<toolchain>/bin/lean`. Setting
`LAKE_OVERRIDE_LEAN=1` makes Lake use `LEAN_SYSROOT` instead, with `<LEAN_SYSROOT>/bin/lean` as the
compiler. `leancc lake` does the following:

1. Resolves the project's toolchain the way elan does: `lean [+toolchain] --print-prefix`, run in
   the current directory.
2. Materialises an overlay sysroot under `$LEANCC_DIR/sysroots/<toolchain>-<hash>/`. It mirrors the
   real one through symlinks (`lib`, `include`, `share`, `src`, `bin/*`), except that
   `bin/lean -> leancc`. It also records `etc/real_lean` and `etc/compiler_id`. The directory is
   created under a temporary name and `rename(2)`d into place, so concurrent launches are safe.
3. `exec`s the toolchain's own `lake` with `LAKE_OVERRIDE_LEAN=1 LEAN_SYSROOT=<overlay>
   LEAN=<overlay>/bin/lean`.

No lakefile changes are needed. Lake identifies the compiler in its traces by `lean --githash`,
which passes through unchanged, so stock `lake build` and `leancc lake build` treat each other's
outputs as up to date.

Invoked as `lean` (the overlay symlink, or a symlink on `PATH`), leancc finds the real compiler
through `<dir>/../etc/real_lean`. Otherwise it uses `LEANCC_REAL_LEAN` or the next `lean` on `PATH`
that is not leancc itself. A launcher such as elan's proxy is resolved to the toolchain binary with
`--print-prefix`.

## 2. Classifying an invocation

| invocation | action |
|---|---|
| `--version`, `--githash`, `--print-prefix`, `--server`, `--worker`, `--run`, `--stdin`, `--deps`, ... | `exec` the real lean |
| no output flag (`-o/-i/-c/-b`) | `exec` the real lean |
| build without `--setup` (Lake older than ~4.22) | bypass: `exec`, counted |
| unknown flag, `--profile`, `--stats`, `--incr-*`, several inputs | bypass |
| source contains `#eval`, `run_cmd`, `run_elab`, `run_meta`, `include_str`, `include_bytes` | bypass unless `LEANCC_CACHE_UNSAFE_IO=1` |
| everything else | cached |

Option parsing follows Lean's `getopt_long` table (`-oX`, `-o X`, `--o=X`, `--o X`). Anything it
does not recognise makes the invocation uncacheable rather than guessed at.

## 3. The cache key

SHA-256 over length-prefixed fields:

| field | content |
|---|---|
| format | `leancc-key-v1` |
| compiler | identity: SHA-256 of `bin/lean` and every `lib/lean/lib*.so*`/`*.dylib`, plus a stat fingerprint (path, size, mtime) of the toolchain's `.olean`/`.ir` files. Memoised by the binaries' stat signature. |
| flags | every flag in order, canonical spelling. Output paths are reduced to their file names (the stored artifacts are named after them). The source and `--setup` paths are dropped. `--plugin`/`--load-dynlib` files are identified by content. `-R` is made relative to the cwd. |
| source | SHA-256 of the `.lean` text |
| source path | omitted when absolute (it is tokenised in replayed messages, see below); otherwise included |
| environment | `LEAN_PATH` (entries below the cwd made relative), `LEAN_MANUAL_ROOT`, `LEAN_ABORT_ON_PANIC` |
| setup | the `--setup` JSON, tokenised. Every string naming an existing file (`importArts` `.olean`/`.olean.server`/`.ir.sig`/`.ir` parts, dynlibs, plugins) is replaced by that file's SHA-256. Whitespace is dropped, because Lake's pretty-printer wraps lines by width, which depends on path lengths. |

The toolchain's own modules (Init, Std, Lean, Lake) are not in `importArts`. Lean resolves them
from its sysroot, so the compiler identity covers them.

### File digests

Lake lists every transitively imported artifact in `--setup`. For a module that imports Mathlib
(module system: `.olean`, `.olean.server`, `.ir.sig`, `.ir` per import) that is about 45,000
files and 6 GB, in a 7 MB JSON file. leancc must not re-read them for every compile:

* `v1/digests` is a 20 MiB shared, `mmap`'ed, open-addressed table mapping (device, inode, size,
  mtime, ctime) to SHA-256. Slots carry an FNV-1a checksum over their contents, so torn or racing
  writes read as misses, never as wrong answers. ctime cannot be set from user space, so
  modifying a file (or even adding a hard link to it) always changes its key.
* Digests computed by reading a file are memoised only once its ctime is two seconds in the past,
  which excludes a same-tick rewrite. Digests of files leancc itself just delivered are recorded
  directly.
* A setup file is tokenised in place (no copies of the path strings). All paths are then validated
  in one batch by up to 16 threads, each keeping its current directory open for single-component
  `fstatat(2)` lookups. Files missing from the memo are hashed in parallel under a cross-process
  lock (`v1/digests.lock`), so concurrent cold compiles hash a dependency tree once instead of once
  each.

A warm hit on such a module takes about 18 ms (45k `fstatat` calls plus reading and hashing the
7 MB key material). For a small project it is a fraction of a millisecond.

## 4. Entries

```
v1/objects/ab/abcdef.../
  manifest            leancc-entry 1 / key / module / compile_ms / tokenized
                      file <flag> <size> <sha256> <name>      one per artifact
                      stdout <size> / stderr <size> / end
  o/Foo.olean  o/Foo.olean.server  o/Foo.olean.private  o/Foo.ir  o/Foo.ir.sig
  i/Foo.ilean  c/Foo.c
  stdout  stderr
```

On a miss the real compiler runs with each output redirected to `stage/<flag>/<basename>`, inside
a private staging directory under `v1/tmp/`. Every file it writes next to an output is captured
without leancc knowing Lean's naming rules. That includes the module system's `.olean.server`,
`.olean.private`, `.ir` and `.ir.sig` siblings, and whatever future versions add. Each artifact is
hashed and scanned for the staging path; if that ever appears, staging would not be transparent,
so leancc refuses to deliver and recompiles in place. The manifest is written last, and the
staging directory becomes the entry with one `rename(2)`.

Outputs are delivered by copying (`copy_file_range` on Linux, so reflinks on btrfs/xfs) into
`<dest>.leancc.<pid>.<n>.tmp` and renaming over the destination. An existing `.olean`, which may be
hard-linked into another worktree or `mmap`'ed by a running Lean, is replaced, never written in
place.

stdout and stderr are stored verbatim, except that occurrences of the absolute source path are
replaced by a placeholder and re-expanded on replay. `--json` diagnostics therefore name the
current worktree's file. Only exit-0 compiles with all requested outputs present are stored.

### Location-specific artifacts

Lean persists linter warnings, including the source file name exactly as passed on the command
line, into the module's `.olean` (`Lean.Linter.lintLogExt`, read back by `lake lint`). Such an
artifact is not location-independent, and serving it to another worktree would not be bit-exact.

After every compile, leancc scans the artifacts and the replayed messages for the source path, the
working directory, the overlay and the toolchain prefix. If any appears, the entry is stored under
`K1 = SHA-256(K0, locations)`, and a marker at `K0` says "location-specific". Such modules still
hit within one worktree (after `lake clean`, branch switches, and so on). In another worktree they
compile once, and so do their dependents, whose import digests differ.

`LEANCC_RELATIVE_PATHS=1` passes Lean the source path relative to the working directory instead
(Lake runs `lean` in the workspace root). Persisted names then become workspace-relative, the
artifacts become location-independent, and every worktree shares every entry. The trade-off is
that those artifacts differ from stock in exactly those strings.

## 5. Concurrency

```
lookup(K0)            hit -> deliver                                        (no lock)
flock(locks/K0, NB)   acquired immediately -> lookup again -> compile, publish, unlock
                      busy -> flock(blocking) -> lookup: hit -> deliver ("coalesced")
                                                       none -> unlock, compile in parallel
```

When N builds need the same uncached module at the same moment, one compiles and N-1 wait and
then take a hit. A waiter that finds no entry, because the holder failed or was killed, drops the
lock and compiles on its own, so a broken module does not serialise N failing compiles. Locks are
`flock(2)`, released by the kernel if a process dies. The publisher unlinks the lock file after
publishing. Every acquirer re-checks the entry, so the unlink cannot let a duplicate through.

The real compiler runs as a child process. SIGINT, SIGTERM, SIGHUP and SIGQUIT are forwarded to it,
and the staging directory is removed before leancc re-raises the signal.

## 6. Statistics and eviction

Counters live in 16 `flock`'ed shard files under `v1/stats/`, so concurrent processes rarely
contend. `leancc gc --max-size S` sorts entries by last use (the manifest's mtime, bumped on every
hit) and retires the oldest: rename into `v1/tmp/` first, then delete, so a concurrent reader never
sees a half-deleted entry. Each stored entry adds to a running size estimate. When the estimate
exceeds `LEANCC_MAX_SIZE`, a detached background process (stdio redirected to `/dev/null`, so Lake
is not kept waiting on pipes) evicts down to 80% of the limit. `gc` also removes staging
directories of dead processes and idle lock files.

## 7. Assumptions and limitations

* **Hermetic elaboration.** The output of a compile is assumed to be determined by the compiler,
  flags, source, imports, options and the environment variables above. This is the same assumption
  Lake's own rebuild logic makes. Sources that visibly do I/O are bypassed. An imported
  metaprogram that reads files during elaboration is invisible to leancc, as it is to Lake.
* Toolchains whose Lake does not pass `--setup` (before ~v4.22) run through leancc unchanged, but
  are not cached.
* `leanir` (opt-in `compiler.postponeCompile`) and native `.c` -> `.o` compilation are not wrapped.
  Use ccache for the latter via `LEAN_CC`.
* POSIX only. Tested on Linux x86-64; the macOS code paths have not been built or tested yet.
  The SHA-256 fast path uses x86 SHA-NI when available.
