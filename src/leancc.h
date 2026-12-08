/*
 * leancc -- a content-addressed compiler cache for Lean 4.
 *
 * Copyright (c) 2026 Andrew Pullin
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */
#ifndef LEANCC_H
#define LEANCC_H

/* Feature-test macros must precede every system header: leancc.h is always included first. */
#if defined(__linux__)
#  ifndef _GNU_SOURCE
#    define _GNU_SOURCE 1
#  endif
#elif defined(__APPLE__)
#  ifndef _DARWIN_C_SOURCE
#    define _DARWIN_C_SOURCE 1
#  endif
#else
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  ifndef _XOPEN_SOURCE
#    define _XOPEN_SOURCE 700
#  endif
#endif

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>

#define LEANCC_VERSION "0.1.0"

/* Bump when the cache key derivation or the entry layout changes; old entries are then ignored. */
#define LEANCC_FORMAT "v1"

#if defined(__GNUC__) || defined(__clang__)
#  define LEANCC_PRINTF(f, a) __attribute__((format(printf, f, a)))
#  define LEANCC_NONNULL_RET __attribute__((returns_nonnull))
#else
#  define LEANCC_PRINTF(f, a)
#  define LEANCC_NONNULL_RET
#endif

/* ------------------------------------------------------------------------------------ util.c */

typedef struct {
    char *buf;
    size_t len, cap;
} strbuf;

void sb_init(strbuf *sb);
void sb_putn(strbuf *sb, const void *data, size_t n);
void sb_puts(strbuf *sb, const char *s);
void sb_putc(strbuf *sb, char c);
void sb_printf(strbuf *sb, const char *fmt, ...) LEANCC_PRINTF(2, 3);
void sb_free(strbuf *sb);

LEANCC_NONNULL_RET void *xmalloc(size_t n);
LEANCC_NONNULL_RET void *xcalloc(size_t n, size_t m);
LEANCC_NONNULL_RET void *xrealloc(void *p, size_t n);
LEANCC_NONNULL_RET char *xstrdup(const char *s);
LEANCC_NONNULL_RET char *xstrndup(const char *s, size_t n);
LEANCC_NONNULL_RET char *xasprintf(const char *fmt, ...) LEANCC_PRINTF(1, 2);

_Noreturn void die(const char *fmt, ...) LEANCC_PRINTF(1, 2);
void warnmsg(const char *fmt, ...) LEANCC_PRINTF(1, 2);

char *read_file(const char *path, size_t *len); /* NUL-terminated; NULL + errno on failure */
int write_all(int fd, const void *data, size_t len);
int write_file_atomic(const char *path, const void *data, size_t len);
int mkdir_p(const char *path);
int rm_rf(const char *path);
LEANCC_NONNULL_RET char *path_dirname(const char *path);
const char *path_basename(const char *path);
LEANCC_NONNULL_RET char *path_join(const char *a, const char *b);
LEANCC_NONNULL_RET char *path_absolute(const char *path); /* lexical: prefix cwd, collapse "." and ".." */
bool path_has_prefix_dir(const char *path, const char *dir);
bool is_regular_file(const char *path);
bool is_executable_file(const char *path);
char *find_in_path(const char *name, const char *skip_realpath);
char *self_exe_path(void);

int64_t mono_ns(void);
int64_t wall_ns(void);
int64_t stat_mtime_ns(const struct stat *st);
int64_t stat_ctime_ns(const struct stat *st);
uint64_t stat_disk_bytes(const struct stat *st);
int set_mtime_now(const char *path);

int copy_file_atomic(const char *src, const char *dst, struct stat *dst_st);
uint64_t fnv1a64(const void *data, size_t n, uint64_t seed);
void hex_encode(const uint8_t *in, size_t n, char *out); /* out: 2n+1 bytes */
bool parse_size(const char *s, uint64_t *out);
void format_size(uint64_t bytes, char out[32]);
void format_duration_ms(double ms, char out[48]);
bool env_flag(const char *name); /* 1/true/yes/on */

/* ---------------------------------------------------------------------------------- sha256.c */

typedef struct {
    uint32_t h[8];
    uint64_t total;
    uint8_t buf[64];
    size_t blen;
} sha256_ctx;

void sha256_init(sha256_ctx *c);
void sha256_update(sha256_ctx *c, const void *data, size_t n);
void sha256_final(sha256_ctx *c, uint8_t out[32]);
void sha256_buf(const void *data, size_t n, uint8_t out[32]);
int sha256_fd(int fd, uint8_t out[32]);
int sha256_fd_buf(int fd, uint8_t out[32], uint8_t *buf, size_t bufsize); /* thread-safe */
const char *sha256_impl(void);
int sha256_selftest(void);

/* ----------------------------------------------------------------------------------- store.c */

struct config {
    char *dir;          /* cache root (LEANCC_DIR) */
    char *data;         /* <dir>/<LEANCC_FORMAT> */
    uint64_t max_size;  /* LEANCC_MAX_SIZE, bytes */
    bool disabled;      /* LEANCC_DISABLE */
    bool readonly;      /* LEANCC_READONLY */
    bool recache;       /* LEANCC_RECACHE */
    bool verify;        /* LEANCC_VERIFY */
    bool unsafe_io;     /* LEANCC_CACHE_UNSAFE_IO */
    const char *log;    /* LEANCC_LOG */
};
extern struct config cfg;

void config_load(void);
LEANCC_NONNULL_RET char *data_path(const char *fmt, ...) LEANCC_PRINTF(1, 2);
void log_event(const char *fmt, ...) LEANCC_PRINTF(1, 2);

/* Content digest of a file, memoised in a shared inode-keyed table. */
int file_digest(const char *path, uint8_t out[32]);

/* Digests of many files at once (the imports listed in a --setup file): validated against the
 * memo in parallel, missing ones hashed in parallel under a cross-process lock so that concurrent
 * cold builds do not all hash the same gigabytes. state: 1 = digest valid, -1 = not a file. */
struct file_id {
    uint64_t dev, ino, size;
    int64_t mtime, ctime; /* ns */
};
struct digest_job {
    const char *path;
    uint8_t digest[32];
    int state;
    struct file_id id;
};
void digest_files(struct digest_job *jobs, size_t n);
void digest_memo_record(const struct stat *st, const uint8_t digest[32]);

enum stat_counter {
    ST_HIT,             /* served from the cache */
    ST_HIT_COALESCED,   /* ... after waiting for a concurrent compile of the same key */
    ST_MISS,            /* compiled and stored */
    ST_MISS_UNSTORED,   /* compiled successfully but could not be stored */
    ST_MISS_LOCATED,    /* stored under a location-specific key (artifacts embed the source path) */
    ST_BYPASS,          /* module build that is not cacheable */
    ST_BYPASS_NOSETUP,
    ST_BYPASS_IO,
    ST_BYPASS_ARGS,
    ST_COMPILE_ERROR,   /* the real compiler failed (never cached) */
    ST_INTERNAL_ERROR,
    ST_COMPILE_MS,      /* wall time spent in the real compiler on misses */
    ST_SAVED_MS,        /* original compile time of every hit */
    ST_HIT_US,          /* total wall time of hits (key + restore) */
    ST_STORED_BYTES,    /* running estimate of the cache size (reset by gc) */
    ST_COUNT
};
void stats_add(const int64_t delta[ST_COUNT]);
void stats_add1(enum stat_counter c, int64_t v);
void stats_read(int64_t out[ST_COUNT]);
void stats_zero(void);
void stats_set_size(int64_t bytes);

int cmd_stats(bool raw);
int cmd_zero_stats(void);
int cmd_gc(int argc, char **argv);
int cmd_clean(void);
void maybe_spawn_gc(void);

/* ------------------------------------------------------------------------------- toolchain.c */

struct toolchain {
    char *real_lean;   /* absolute path of the real `lean` executable */
    char *prefix;      /* its installation prefix (`lean --print-prefix`) */
    char id[65];       /* compiler identity (hex SHA-256) */
};

/* Locate the real compiler for a wrapper-mode invocation. Returns 0 on success. */
int resolve_real_lean(const char *argv0, char **real_lean, char **overlay);
/* Compute (or load) the compiler identity of `real_lean`. */
int compiler_identity(const char *real_lean, const char *overlay, char id[65]);
/* The toolchain binary behind `real_lean` (resolves launchers such as elan's proxy). */
char *toolchain_lean(const char *real_lean);
int cmd_lake(int argc, char **argv);
int cmd_env(int argc, char **argv);

/* ------------------------------------------------------------------------------------ wrap.c */

int wrap_main(const char *argv0, int argc, char **argv);

#endif /* LEANCC_H */
