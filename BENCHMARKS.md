# Benchmarks

Measured with [`bench/bench.sh`](bench/bench.sh) on an otherwise idle machine, December 2026.

## Setup

| | |
|---|---|
| machine | AMD Ryzen Threadripper PRO 7975WX, 32 cores / 64 threads, 128 GiB RAM, NVMe SSD (ext4), Linux 7.0 |
| project | [lsernau/grh-lean](https://github.com/lsernau/grh-lean) at `72fead1`, `grh-compact` edition |
| toolchain | Lean v4.35.0, Mathlib `56a00585` (prebuilt, `lake exe cache get`) |
| target | `lake build Lib.Cohomology.ProjectiveLine.PerfectLine`: 59 project modules (about 8,800 lines) on top of Mathlib, 9,105 Lake jobs |
| imports | every module's `--setup` file lists **45,213 imported artifacts (6.15 GB)**. Mathlib uses the module system, so each import has `.olean`, `.olean.server`, `.ir.sig` and `.ir` |
| method | *cold* = `rm -rf .lake/build` (Mathlib untouched), all cores. Stock and leancc cold builds interleaved over 3 rounds. Every leancc cold build starts from an empty cache, including the file-digest memo. Wall and CPU (user+sys over Lake and every compiler process) from GNU `time`. |

## Results

| scenario | wall | CPU | vs stock cold |
|---|---:|---:|---:|
| stock `lake build`, everything already up to date (Lake's floor) | 2.21 s | 4.6 s | |
| stock `lake build`, cold | **204.51 s** | 787.8 s | 1× |
| `leancc lake build`, cold, empty cache | **205.39 s** | 797.7 s | **+0.43%** wall, +1.3% CPU |
| `leancc lake build` after `lake clean` | **5.99 s** | 22.3 s | **34× faster**, 35× less CPU |
| fresh `git worktree add` elsewhere, `LEANCC_RELATIVE_PATHS=1` | **7.69 s** | 27.5 s | **27× faster**, 59/59 hits |
| fresh `git worktree add` elsewhere, default mode | 148.86 s | 607.8 s | 1.4×: 21 hits, 38 recompiled (see below) |
| the same new worktree, second build after `lake clean` | 6.15 s | 22.6 s | 33× |

Cold and warm rows are means of three runs. Individual runs were 204.32–204.72 s (stock cold),
204.73–205.81 s (leancc cold) and 5.92–6.04 s (leancc warm). Raw data is at the end.

### Per-module hit latency

| | mean | median | p95 | max |
|---|---:|---:|---:|---:|
| this project (45,213 imports per module), 3 × 59 hits | 18.0 ms | 17.9 ms | 19.4 ms | 20.3 ms |
| small project (`tests/fixtures/chain`, a few imports per module), 18 hits | 0.45 ms | 0.41 ms | | 0.84 ms |

Measured inside leancc, from entry to the last byte of replayed output (`LEANCC_LOG`). For a
Mathlib-scale module the time goes to the work that makes a hit trustworthy. leancc reads and
tokenises the 6.7 MB `--setup` file (about 3 ms) and validates all 45,213 imports against the
digest memo with 16 threads (one `fstatat` each, about 6 ms). It then hashes the key material
(about 2 ms) and delivers three artifacts with `copy_file_range` plus atomic renames (about 1 ms).
Compiling one of these modules takes 1–60 s.

The warm build's 6.0 s is Lake's own 2.2 s up-to-date floor, plus Lake running 59 jobs along the
import graph's critical path, plus the hits.

### Cold overhead

+0.43% wall and +1.3% CPU with a completely empty cache. Every miss hashes and scans the compiler's
outputs once, stages and publishes them, and copies them back. The first module also SHA-256s the
6 GB of Mathlib imports into the digest memo. That happens once per machine: in parallel, under a
cross-process lock so that concurrently starting compiles do not each hash it, in about 0.5 s.

### Worktrees and location-specific artifacts

10 of the 59 modules emit linter warnings (deprecated syntax and names). Lean persists those
warnings into the `.olean`, together with the source path exactly as Lake passed it, which is
absolute (`Lean.Linter.lintLogExt`, read by `lake lint`). Their artifacts genuinely differ between
two checkouts, and leancc's default mode is bit-exact. It keys such entries by location, so in a
new worktree those 10 modules, and the 28 modules that transitively import them, compile once.
After that, the worktree hits 100% (6.15 s).

With `LEANCC_RELATIVE_PATHS=1`, leancc passes Lean the workspace-relative source path instead.
The persisted names become relative, every artifact is location-independent, and the fresh
worktree takes 59/59 hits in 7.69 s.

The worktree runs' maximum hit latency (about 230 ms) is the first module re-hashing the Mathlib
tree once. The benchmark shares dependencies with `cp -al`, and adding a hard link changes a file's
ctime, which the digest memo correctly treats as a possible modification.

### Pass-through

`lean --githash` through the overlay sysroot takes 27.44 ms, against 27.46 ms for the real binary
(noise). leancc's own cost for non-build invocations is one extra `execve`, about 0.35–0.45 ms on
this machine, most of it the kernel's exec and the dynamic loader. Lake makes one such call per
build.

## Reproduce

```sh
git clone https://github.com/lsernau/grh-lean && cd grh-lean/grh-compact
lake exe cache get
/path/to/leancc/bench/bench.sh . Lib.Cohomology.ProjectiveLine.PerfectLine 3
```

`bench.sh` runs every scenario above and writes `results.txt` plus per-run logs to
`$BENCH_OUT` (default `/tmp/leancc-bench-results`). A full run takes about 30 minutes on this
machine.

## Raw results

```
# leancc benchmark: grh-lean/grh-compact target Lib.Cohomology.ProjectiveLine.PerfectLine, 3 runs
# host: 64 hardware threads, 125 GiB, Linux 7.0.0-38-generic
# lean: Lean (version 4.35.0, x86_64-unknown-linux-gnu, commit eb6cafb7290e8bd5f2937522d8d804f58f02bafc, Release)
# leancc: leancc 0.1.0, sha256: (x86 SHA-NI): ok
stock-noop       wall=    2.21s  cpu=     4.6s  load-before=1.04 1.67 2.68
stock-cold-1     wall=  204.50s  cpu=   788.6s  load-before=1.19 1.70 2.68
leancc-cold-1    wall=  204.73s  cpu=   797.0s  load-before=3.23 2.84 2.97
leancc-warm-1    wall=    5.92s  cpu=    22.2s  load-before=3.17 3.30 3.15
                 hits=59  mean=18.17 ms  median=18.04 ms  p95=19.49 ms  max=20.26 ms
stock-cold-2     wall=  204.72s  cpu=   788.4s  load-before=3.32 3.33 3.16
leancc-cold-2    wall=  205.62s  cpu=   797.6s  load-before=3.61 3.72 3.37
leancc-warm-2    wall=    6.04s  cpu=    22.5s  load-before=3.95 4.06 3.59
                 hits=59  mean=18.07 ms  median=17.92 ms  p95=19.50 ms  max=19.72 ms
stock-cold-3     wall=  204.32s  cpu=   786.3s  load-before=4.12 4.09 3.60
leancc-cold-3    wall=  205.81s  cpu=   798.6s  load-before=3.59 4.11 3.72
leancc-warm-3    wall=    6.02s  cpu=    22.2s  load-before=4.20 4.48 3.97
                 hits=59  mean=17.88 ms  median=17.81 ms  p95=19.29 ms  max=19.70 ms
# cache after cold build: 69 entries, 129515520 bytes, 10 location-specific
worktree-warm    wall=  148.86s  cpu=   607.8s  load-before=4.09 4.45 3.96
                 hits=21  mean=28.24 ms  median=17.79 ms  p95=19.72 ms  max=233.25 ms  misses=38
worktree-again   wall=    6.15s  cpu=    22.6s  load-before=3.87 4.66 4.15
                 hits=59  mean=18.05 ms  median=17.91 ms  p95=19.65 ms  max=22.17 ms  misses=0
rel-cold         wall=  206.09s  cpu=   798.3s  load-before=3.88 4.65 4.15
rel-worktree     wall=    7.69s  cpu=    27.5s  load-before=4.08 4.63 4.26
                 hits=59  mean=21.41 ms  median=17.65 ms  p95=19.39 ms  max=232.22 ms  misses=0
```

Small project (`tests/fixtures/chain`, Lean v4.35.0): stock cold 2.53 s, leancc cold 2.65 s,
leancc warm 0.33 s (its `#eval` module is always recompiled), stock no-op 0.13 s.
