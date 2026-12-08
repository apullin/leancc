/*
 * leancc -- a content-addressed compiler cache for Lean 4.
 *
 * Copyright (c) 2026 Andrew Pullin
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */
#include "leancc.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *f)
{
    fprintf(f,
            "leancc %s -- a content-addressed compiler cache for Lean 4\n"
            "\n"
            "Usage:\n"
            "  leancc lake [+toolchain] [ARGS...]  run Lake with every module build going through the cache\n"
            "  leancc lean [ARGS...]               run the compiler through the cache (same as invoking\n"
            "                                      leancc under the name `lean`)\n"
            "  leancc stats [--raw]                show cache statistics (--raw: machine-readable)\n"
            "  leancc zero-stats                   reset the statistics counters\n"
            "  leancc gc [--max-size SIZE]         evict least-recently-used entries down to SIZE\n"
            "                                      (default: LEANCC_MAX_SIZE)\n"
            "  leancc clean                        remove every cache entry\n"
            "  leancc env [+toolchain]             print shell exports that route plain `lake` through\n"
            "                                      the cache for the current project's toolchain\n"
            "  leancc hash FILE...                 print the content digests leancc uses for FILEs\n"
            "  leancc --version | --help\n"
            "\n"
            "Environment:\n"
            "  LEANCC_DIR               cache directory (default: ~/.cache/leancc)\n"
            "  LEANCC_MAX_SIZE          size limit, e.g. 20G (default); exceeding it starts background eviction\n"
            "  LEANCC_DISABLE=1         pass every invocation straight to lean\n"
            "  LEANCC_READONLY=1        use existing entries, never store new ones\n"
            "  LEANCC_RECACHE=1         ignore existing entries (recompile and overwrite)\n"
            "  LEANCC_VERIFY=1          re-hash cached outputs before every hit\n"
            "  LEANCC_CACHE_UNSAFE_IO=1 also cache modules using #eval, run_cmd, include_str, ...\n"
            "  LEANCC_RELATIVE_PATHS=1  pass lean workspace-relative source paths, so that artifacts\n"
            "                           embedding their path (linter warnings) are shared across worktrees\n"
            "  LEANCC_REAL_LEAN=PATH    compiler to wrap in `leancc lean` mode (default: next lean on PATH)\n"
            "  LEANCC_LOG=FILE          append one line per cache decision to FILE\n"
            "  LEANCC_DEBUG_KEY=1       print every field of each cache key to stderr\n"
            "  LEANCC_THREADS=N         threads for validating/hashing imports (default 16)\n"
            "\n"
            "SIZE accepts K, M, G and T suffixes (binary multiples). See README.md for how the cache\n"
            "key is derived and when invocations are bypassed.\n",
            LEANCC_VERSION);
}

static int cmd_hash(int argc, char **argv)
{
    int rc = 0;
    for (int i = 0; i < argc; i++) {
        uint8_t d[32];
        char hex[65];
        if (file_digest(argv[i], d) < 0) {
            warnmsg("%s: %s", argv[i], strerror(errno ? errno : EINVAL));
            rc = 1;
            continue;
        }
        hex_encode(d, 32, hex);
        printf("%s  %s\n", hex, argv[i]);
    }
    return rc;
}

int main(int argc, char **argv)
{
    config_load();
    const char *name = argc > 0 ? path_basename(argv[0]) : "leancc";

    /* Installed (or symlinked) under the name `lean`: pure compiler-wrapper mode. */
    if (!strcmp(name, "lean")) return wrap_main(argv[0], argc - 1, argv + 1);

    if (argc < 2) {
        usage(stderr);
        return 2;
    }
    const char *cmd = argv[1];
    if (!strcmp(cmd, "lake")) return cmd_lake(argc - 1, argv + 1);
    if (!strcmp(cmd, "lean")) return wrap_main(argv[0], argc - 2, argv + 2);
    if (!strcmp(cmd, "stats") || !strcmp(cmd, "--show-stats") || !strcmp(cmd, "-s"))
        return cmd_stats(argc > 2 && !strcmp(argv[2], "--raw"));
    if (!strcmp(cmd, "zero-stats") || !strcmp(cmd, "--zero-stats") || !strcmp(cmd, "-z")) return cmd_zero_stats();
    if (!strcmp(cmd, "gc")) return cmd_gc(argc - 2, argv + 2);
    if (!strcmp(cmd, "clean")) return cmd_clean();
    if (!strcmp(cmd, "env")) return cmd_env(argc - 1, argv + 1);
    if (!strcmp(cmd, "hash")) return cmd_hash(argc - 2, argv + 2);
    if (!strcmp(cmd, "--version") || !strcmp(cmd, "version")) {
        printf("leancc %s\n", LEANCC_VERSION);
        return 0;
    }
    if (!strcmp(cmd, "--help") || !strcmp(cmd, "-h") || !strcmp(cmd, "help")) {
        usage(stdout);
        return 0;
    }
    if (!strcmp(cmd, "selftest")) {
        int rc = sha256_selftest();
        printf("sha256 (%s): %s\n", sha256_impl(), rc ? "FAILED" : "ok");
        return rc;
    }
    /* Anything else is a compiler command line: `leancc Foo.lean -o Foo.olean ...`. */
    return wrap_main(argv[0], argc - 1, argv + 1);
}
