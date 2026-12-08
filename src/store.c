/*
 * leancc -- cache directory: configuration, file-digest memo, statistics, eviction.
 *
 * Layout of $LEANCC_DIR (default ~/.cache/leancc):
 *
 *   v1/objects/<k0k1>/<key>/   one published entry per cache key (see wrap.c)
 *   v1/tmp/                    staging directories; entries are published with rename(2)
 *   v1/locks/<k0k1>/<key>      per-key flock(2) files (thundering-herd coalescing)
 *   v1/stats/<0..15>           sharded counters, updated under flock(2)
 *   v1/digests                 shared memo: (dev, inode, size, mtime, ctime) -> SHA-256
 *   v1/compilers/<sig>         memoised compiler identities
 *   sysroots/<toolchain>-<id>  overlay sysroots used by `leancc lake`
 *
 * Copyright (c) 2026 Andrew Pullin
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */
#include "leancc.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

struct config cfg;

#define DEFAULT_MAX_SIZE ((uint64_t)20 << 30) /* 20 GiB */

void config_load(void)
{
    const char *d = getenv("LEANCC_DIR");
    if (d && *d) {
        cfg.dir = path_absolute(d);
    } else {
        const char *home = getenv("HOME");
        if (!home || !*home) home = "/tmp";
#if defined(__APPLE__)
        cfg.dir = xasprintf("%s/Library/Caches/leancc", home);
#else
        const char *xdg = getenv("XDG_CACHE_HOME");
        if (xdg && xdg[0] == '/') cfg.dir = xasprintf("%s/leancc", xdg);
        else cfg.dir = xasprintf("%s/.cache/leancc", home);
#endif
    }
    cfg.data = xasprintf("%s/%s", cfg.dir, LEANCC_FORMAT);
    cfg.max_size = DEFAULT_MAX_SIZE;
    const char *m = getenv("LEANCC_MAX_SIZE");
    if (m && *m && !parse_size(m, &cfg.max_size)) {
        warnmsg("ignoring invalid LEANCC_MAX_SIZE=%s", m);
        cfg.max_size = DEFAULT_MAX_SIZE;
    }
    cfg.disabled = env_flag("LEANCC_DISABLE");
    cfg.readonly = env_flag("LEANCC_READONLY");
    cfg.recache = env_flag("LEANCC_RECACHE");
    cfg.verify = env_flag("LEANCC_VERIFY");
    cfg.unsafe_io = env_flag("LEANCC_CACHE_UNSAFE_IO");
    const char *log = getenv("LEANCC_LOG");
    cfg.log = (log && *log) ? log : NULL;
}

char *data_path(const char *fmt, ...)
{
    char rel[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(rel, sizeof rel, fmt, ap);
    va_end(ap);
    return path_join(cfg.data, rel);
}

void log_event(const char *fmt, ...)
{
    if (!cfg.log) return;
    char line[2048];
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    int n = (int)strftime(line, sizeof line, "%Y-%m-%dT%H:%M:%S", &tm);
    n += snprintf(line + n, sizeof line - (size_t)n, " [%ld] ", (long)getpid());
    va_list ap;
    va_start(ap, fmt);
    if ((size_t)n < sizeof line) vsnprintf(line + n, sizeof line - (size_t)n, fmt, ap);
    va_end(ap);
    size_t len = strlen(line);
    if (len + 1 < sizeof line) line[len++] = '\n';
    int fd = open(cfg.log, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0666);
    if (fd < 0) return;
    (void)write_all(fd, line, len);
    close(fd);
}

/* ------------------------------------------------------------------------ file digest memo */
/*
 * Lake hands the compiler the *paths* of every transitively imported artifact; the cache key needs
 * their *contents*. Re-reading thousands of .olean files per invocation would cost seconds, so
 * digests are memoised in a fixed-size, lock-free, mmap'ed table keyed by the file's identity
 * (device, inode, size, mtime, ctime). Each slot carries a checksum over its other fields, so a
 * torn or racing write is simply a memo miss and never a wrong answer.
 *
 * ctime cannot be set from user space, so any modification of a file changes its key. A digest
 * computed by reading a file is only memoised once the file's ctime is safely in the past (no
 * same-tick rewrite can collide); digests of files leancc itself just wrote are recorded directly.
 */

#define MEMO_SLOTS (1u << 18) /* 262144 slots x 80 bytes = 20 MiB */
#define MEMO_PROBE 8
#define MEMO_SEED 0x6c65616e63630001ULL
#define MEMO_SETTLE_NS ((int64_t)2000000000) /* 2 s */

struct memo_slot {
    uint64_t dev, ino, size;
    int64_t mtime, ctime;
    uint8_t digest[32];
    uint64_t check;
};

static struct memo_slot *memo;
static bool memo_opened;

static int memo_create(const char *path, size_t bytes)
{
    char *tmp = xasprintf("%s.%ld.new", path, (long)getpid());
    int fd = open(tmp, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    int rc = -1;
    if (fd >= 0) {
        if (ftruncate(fd, (off_t)bytes) == 0 && rename(tmp, path) == 0) rc = 0;
        close(fd);
    }
    if (rc) unlink(tmp);
    free(tmp);
    return rc;
}

static void memo_open(void)
{
    if (memo_opened) return;
    memo_opened = true;
    const size_t bytes = (size_t)MEMO_SLOTS * sizeof(struct memo_slot);
    char *path = data_path("digests");
    for (int attempt = 0; attempt < 2 && !memo; attempt++) {
        int fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            if (errno != ENOENT || mkdir_p(cfg.data) < 0 || memo_create(path, bytes) < 0) break;
            continue;
        }
        struct stat st;
        if (fstat(fd, &st) < 0 || (size_t)st.st_size != bytes) {
            close(fd);
            if (memo_create(path, bytes) < 0) break;
            continue;
        }
        void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        close(fd);
        if (p != MAP_FAILED) memo = p;
    }
    free(path);
}

static uint64_t slot_check(const struct memo_slot *s)
{
    return fnv1a64(s, offsetof(struct memo_slot, check), MEMO_SEED);
}

static void file_id_of(const struct stat *st, struct file_id *id)
{
    id->dev = (uint64_t)st->st_dev;
    id->ino = (uint64_t)st->st_ino;
    id->size = (uint64_t)st->st_size;
    id->mtime = stat_mtime_ns(st);
    id->ctime = stat_ctime_ns(st);
}

static void slot_fill(struct memo_slot *s, const struct file_id *id)
{
    memset(s, 0, sizeof *s);
    s->dev = id->dev;
    s->ino = id->ino;
    s->size = id->size;
    s->mtime = id->mtime;
    s->ctime = id->ctime;
}

static size_t slot_home(const struct memo_slot *s)
{
    return (size_t)(fnv1a64(&s->dev, 2 * sizeof(uint64_t), MEMO_SEED) % MEMO_SLOTS);
}

static bool memo_lookup(const struct file_id *id, uint8_t out[32])
{
    memo_open();
    if (!memo) return false;
    struct memo_slot want, got;
    slot_fill(&want, id);
    size_t h = slot_home(&want);
    for (size_t i = 0; i < MEMO_PROBE; i++) {
        memcpy(&got, &memo[(h + i) % MEMO_SLOTS], sizeof got);
        atomic_thread_fence(memory_order_acquire);
        if (got.dev == want.dev && got.ino == want.ino && got.size == want.size &&
            got.mtime == want.mtime && got.ctime == want.ctime && got.check == slot_check(&got)) {
            memcpy(out, got.digest, 32);
            return true;
        }
    }
    return false;
}

static void memo_record(const struct file_id *id, const uint8_t digest[32])
{
    if (id->ino == 0) return;
    memo_open();
    if (!memo) return;
    struct memo_slot s, cur;
    slot_fill(&s, id);
    memcpy(s.digest, digest, 32);
    s.check = slot_check(&s);
    size_t h = slot_home(&s), victim = (h + (size_t)(s.check % MEMO_PROBE)) % MEMO_SLOTS;
    for (size_t i = 0; i < MEMO_PROBE; i++) {
        size_t idx = (h + i) % MEMO_SLOTS;
        memcpy(&cur, &memo[idx], sizeof cur);
        bool valid = cur.check == slot_check(&cur);
        if (!valid || (cur.dev == s.dev && cur.ino == s.ino)) {
            victim = idx;
            break;
        }
    }
    struct memo_slot *dst = &memo[victim];
    memcpy(dst, &s, offsetof(struct memo_slot, check));
    atomic_thread_fence(memory_order_release);
    dst->check = s.check;
}

void digest_memo_record(const struct stat *st, const uint8_t digest[32])
{
    if (!st) return;
    struct file_id id;
    file_id_of(st, &id);
    memo_record(&id, digest);
}

static bool same_identity(const struct file_id *a, const struct stat *b)
{
    struct file_id x;
    file_id_of(b, &x);
    return !memcmp(a, &x, sizeof x);
}

/* A digest computed by reading a file is memoised only once its ctime is safely in the past. */
static void memo_record_settled(const struct file_id *id, const uint8_t digest[32])
{
    int64_t newest = id->ctime > id->mtime ? id->ctime : id->mtime;
    if (wall_ns() - newest > MEMO_SETTLE_NS) memo_record(id, digest);
}

int file_digest(const char *path, uint8_t out[32])
{
    struct stat st;
    if (stat(path, &st) < 0 || !S_ISREG(st.st_mode)) return -1;
    struct file_id id;
    file_id_of(&st, &id);
    if (memo_lookup(&id, out)) return 0;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    int rc = sha256_fd(fd, out);
    struct stat after;
    bool stable = rc == 0 && fstat(fd, &after) == 0 && same_identity(&id, &after);
    close(fd);
    if (rc) return -1;
    if (stable) memo_record_settled(&id, out);
    return 0;
}

/* Parallel bulk digests. Workers take contiguous chunks of the job list (Lake lists the parts of
 * one module, which live in one directory, next to each other) and keep the last directory open,
 * so most lookups are a single-component fstatat(2). */

#define DIGEST_CHUNK 64

struct digest_pool {
    struct digest_job *jobs;
    size_t n;
    atomic_size_t next;
    int phase; /* 1: stat + memo lookup, 2: hash what is still missing */
};

struct dircache {
    char dir[PATH_MAX];
    size_t len;
    int fd;
};

/* Directory fd for `path` (cached) and the offset of its basename; -1 if unusable. */
static int dir_fd_for(struct dircache *dc, const char *path, const char **base)
{
    const char *slash = strrchr(path, '/');
    if (!slash || slash == path) return -1;
    size_t len = (size_t)(slash - path);
    *base = slash + 1;
    if (dc->fd >= 0 && dc->len == len && !memcmp(dc->dir, path, len)) return dc->fd;
    if (dc->fd >= 0) close(dc->fd);
    dc->fd = -1;
    if (len >= sizeof dc->dir) return -1;
    memcpy(dc->dir, path, len);
    dc->dir[len] = 0;
    dc->len = len;
    dc->fd = open(dc->dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    return dc->fd;
}

static void digest_one(struct digest_job *j, int phase, struct dircache *dc, uint8_t *buf, size_t bufsize)
{
    const char *base = NULL;
    int dfd = dir_fd_for(dc, j->path, &base);
    if (phase == 1) {
        struct stat st;
        int rc = dfd >= 0 ? fstatat(dfd, base, &st, 0) : stat(j->path, &st);
        if (rc < 0 || !S_ISREG(st.st_mode)) {
            j->state = -1;
            return;
        }
        file_id_of(&st, &j->id);
        j->state = memo_lookup(&j->id, j->digest) ? 1 : 0;
        return;
    }
    if (j->state != 0) return;
    int fd = dfd >= 0 ? openat(dfd, base, O_RDONLY | O_CLOEXEC) : open(j->path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        j->state = -1;
        return;
    }
    struct stat after;
    int rc = sha256_fd_buf(fd, j->digest, buf, bufsize);
    bool stable = rc == 0 && fstat(fd, &after) == 0 && same_identity(&j->id, &after);
    close(fd);
    if (rc) {
        j->state = -1;
        return;
    }
    j->state = 1;
    if (stable) memo_record_settled(&j->id, j->digest);
}

static void *digest_worker(void *arg)
{
    struct digest_pool *p = arg;
    struct dircache dc = {.fd = -1};
    size_t bufsize = p->phase == 2 ? (size_t)1 << 18 : 0;
    uint8_t *buf = bufsize ? xmalloc(bufsize) : NULL;
    for (;;) {
        size_t start = atomic_fetch_add(&p->next, DIGEST_CHUNK);
        if (start >= p->n) break;
        size_t end = start + DIGEST_CHUNK < p->n ? start + DIGEST_CHUNK : p->n;
        for (size_t i = start; i < end; i++) digest_one(&p->jobs[i], p->phase, &dc, buf, bufsize);
    }
    if (dc.fd >= 0) close(dc.fd);
    free(buf);
    return NULL;
}

static void run_pool(struct digest_job *jobs, size_t n, int phase, size_t work)
{
    struct digest_pool p = {.jobs = jobs, .n = n, .phase = phase};
    atomic_init(&p.next, 0);
    long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    size_t cap = 16;
    const char *env = getenv("LEANCC_THREADS");
    if (env && *env) cap = (size_t)strtoul(env, NULL, 10);
    if (cap < 1) cap = 1;
    if (cap > 32) cap = 32;
    size_t want = work / (phase == 1 ? 2048 : 8) + 1;
    size_t nt = want < cap ? want : cap;
    if (cpus > 0 && nt > (size_t)cpus) nt = (size_t)cpus;
    pthread_t tid[32];
    size_t started = 0;
    for (size_t t = 1; t < nt; t++)
        if (pthread_create(&tid[started], NULL, digest_worker, &p) == 0) started++;
    digest_worker(&p);
    for (size_t t = 0; t < started; t++) pthread_join(tid[t], NULL);
}

void digest_files(struct digest_job *jobs, size_t n)
{
    if (!n) return;
    memo_open();
    (void)sha256_impl(); /* initialise the dispatch before any thread uses it */
    run_pool(jobs, n, 1, n);
    size_t missing = 0;
    for (size_t i = 0; i < n; i++) missing += jobs[i].state == 0;
    if (!missing) return;
    /* Many unknown files (typically a dependency tree seen for the first time): hash them once,
     * under a cross-process lock, instead of in every concurrent compile. */
    int lfd = -1;
    if (missing > 32) {
        char *lp = data_path("digests.lock");
        lfd = open(lp, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
        free(lp);
        if (lfd >= 0) {
            while (flock(lfd, LOCK_EX) < 0 && errno == EINTR) {}
            for (size_t i = 0; i < n; i++) /* someone else may have hashed them meanwhile */
                if (jobs[i].state == 0 && memo_lookup(&jobs[i].id, jobs[i].digest)) jobs[i].state = 1;
        }
    }
    missing = 0;
    for (size_t i = 0; i < n; i++) missing += jobs[i].state == 0;
    if (missing) run_pool(jobs, n, 2, missing);
    if (lfd >= 0) close(lfd);
}

/* ------------------------------------------------------------------------------- statistics */

#define STAT_SHARDS 16

static const char *const stat_names[ST_COUNT] = {
    "hit", "hit_coalesced", "miss", "miss_unstored", "miss_located", "bypass", "bypass_nosetup", "bypass_io",
    "bypass_args", "compile_error", "internal_error", "compile_ms", "saved_ms",
    "hit_us", "stored_bytes",
};

static void stats_parse(const char *text, int64_t vals[ST_COUNT])
{
    const char *p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        const char *sp = memchr(p, ' ', len);
        if (sp) {
            for (int i = 0; i < ST_COUNT; i++) {
                size_t nl = strlen(stat_names[i]);
                if ((size_t)(sp - p) == nl && !memcmp(p, stat_names[i], nl)) {
                    vals[i] += strtoll(sp + 1, NULL, 10);
                    break;
                }
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
}

static int shard_open(int shard, int lock)
{
    char *dir = data_path("stats");
    char *path = xasprintf("%s/%d", dir, shard);
    int fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    if (fd < 0 && errno == ENOENT && mkdir_p(dir) == 0)
        fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    free(path);
    free(dir);
    if (fd < 0) return -1;
    while (flock(fd, lock) < 0) {
        if (errno != EINTR) {
            close(fd);
            return -1;
        }
    }
    return fd;
}

static void shard_read(int fd, int64_t vals[ST_COUNT])
{
    char buf[4096];
    ssize_t n = pread(fd, buf, sizeof buf - 1, 0);
    if (n <= 0) return;
    buf[n] = 0;
    stats_parse(buf, vals);
}

static void shard_write(int fd, const int64_t vals[ST_COUNT])
{
    strbuf sb;
    sb_init(&sb);
    for (int i = 0; i < ST_COUNT; i++) sb_printf(&sb, "%s %lld\n", stat_names[i], (long long)vals[i]);
    if (pwrite(fd, sb.buf, sb.len, 0) == (ssize_t)sb.len) (void)!ftruncate(fd, (off_t)sb.len);
    sb_free(&sb);
}

void stats_add(const int64_t delta[ST_COUNT])
{
    int fd = shard_open((int)(getpid() % STAT_SHARDS), LOCK_EX);
    if (fd < 0) return;
    int64_t vals[ST_COUNT] = {0};
    shard_read(fd, vals);
    for (int i = 0; i < ST_COUNT; i++) vals[i] += delta[i];
    shard_write(fd, vals);
    close(fd);
}

void stats_add1(enum stat_counter c, int64_t v)
{
    int64_t delta[ST_COUNT] = {0};
    delta[c] = v;
    stats_add(delta);
}

void stats_read(int64_t out[ST_COUNT])
{
    memset(out, 0, sizeof(int64_t) * ST_COUNT);
    char *dir = data_path("stats");
    for (int s = 0; s < STAT_SHARDS; s++) {
        char *path = xasprintf("%s/%d", dir, s);
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        free(path);
        if (fd < 0) continue;
        while (flock(fd, LOCK_SH) < 0 && errno == EINTR) {}
        shard_read(fd, out);
        close(fd);
    }
    free(dir);
}

static void stats_rewrite_all(bool zero_counters, bool set_size, int64_t size)
{
    for (int s = 0; s < STAT_SHARDS; s++) {
        int fd = shard_open(s, LOCK_EX);
        if (fd < 0) continue;
        int64_t vals[ST_COUNT] = {0};
        shard_read(fd, vals);
        if (zero_counters)
            for (int i = 0; i < ST_COUNT; i++)
                if (i != ST_STORED_BYTES) vals[i] = 0;
        if (set_size) vals[ST_STORED_BYTES] = (s == 0) ? size : 0;
        shard_write(fd, vals);
        close(fd);
    }
}

void stats_zero(void) { stats_rewrite_all(true, false, 0); }
void stats_set_size(int64_t bytes) { stats_rewrite_all(false, true, bytes); }

/* ------------------------------------------------------------------------- cache inventory */

struct entry {
    char *path;
    int64_t last_use;
    uint64_t bytes;
};

static uint64_t tree_bytes(const char *path)
{
    struct stat st;
    if (lstat(path, &st) < 0) return 0;
    if (!S_ISDIR(st.st_mode)) return stat_disk_bytes(&st);
    uint64_t total = stat_disk_bytes(&st);
    DIR *d = opendir(path);
    if (!d) return total;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char *child = path_join(path, e->d_name);
        total += tree_bytes(child);
        free(child);
    }
    closedir(d);
    return total;
}

static struct entry *list_entries(size_t *count, uint64_t *total)
{
    size_t n = 0, cap = 256;
    struct entry *v = xmalloc(cap * sizeof *v);
    *total = 0;
    char *objects = data_path("objects");
    DIR *d0 = opendir(objects);
    if (d0) {
        struct dirent *e0;
        while ((e0 = readdir(d0)) != NULL) {
            if (e0->d_name[0] == '.') continue;
            char *sub = path_join(objects, e0->d_name);
            DIR *d1 = opendir(sub);
            if (d1) {
                struct dirent *e1;
                while ((e1 = readdir(d1)) != NULL) {
                    if (e1->d_name[0] == '.') continue;
                    if (n == cap) v = xrealloc(v, (cap *= 2) * sizeof *v);
                    struct entry *en = &v[n++];
                    en->path = path_join(sub, e1->d_name);
                    char *man = path_join(en->path, "manifest");
                    struct stat st;
                    en->last_use = stat(man, &st) == 0 ? stat_mtime_ns(&st) : 0;
                    free(man);
                    en->bytes = tree_bytes(en->path);
                    *total += en->bytes;
                }
                closedir(d1);
            }
            free(sub);
        }
        closedir(d0);
    }
    free(objects);
    *count = n;
    return v;
}

static void free_entries(struct entry *v, size_t n)
{
    for (size_t i = 0; i < n; i++) free(v[i].path);
    free(v);
}

static int cmp_last_use(const void *a, const void *b)
{
    const struct entry *x = a, *y = b;
    return (x->last_use > y->last_use) - (x->last_use < y->last_use);
}

/* Remove a directory tree without exposing a half-deleted entry: rename it away first. */
static int retire(const char *path)
{
    static unsigned n;
    char *tmpdir = data_path("tmp");
    mkdir_p(tmpdir);
    char *grave = xasprintf("%s/retired.%ld.%u", tmpdir, (long)getpid(), n++);
    int rc = rename(path, grave) == 0 ? rm_rf(grave) : (errno == ENOENT ? 0 : rm_rf(path));
    free(grave);
    free(tmpdir);
    return rc;
}

/* Delete abandoned staging directories and idle lock files. */
static void sweep_scratch(void)
{
    int64_t now = wall_ns();
    char *tmpdir = data_path("tmp");
    DIR *d = opendir(tmpdir);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            if (e->d_name[0] == '.') continue;
            char *p = path_join(tmpdir, e->d_name);
            struct stat st;
            if (lstat(p, &st) == 0) {
                int64_t age = now - stat_mtime_ns(&st);
                /* names look like "<key>.<pid>.<n>" or "retired.<pid>.<n>" */
                long pid = 0;
                const char *dot = strchr(e->d_name, '.');
                if (dot) pid = strtol(dot + 1, NULL, 10);
                bool owner_dead = pid > 0 && kill((pid_t)pid, 0) < 0 && errno == ESRCH;
                if ((owner_dead && age > (int64_t)3600 * 1000000000) || age > (int64_t)7 * 86400 * 1000000000)
                    rm_rf(p);
            }
            free(p);
        }
        closedir(d);
    }
    free(tmpdir);

    char *locks = data_path("locks");
    DIR *d0 = opendir(locks);
    if (d0) {
        struct dirent *e0;
        while ((e0 = readdir(d0)) != NULL) {
            if (e0->d_name[0] == '.') continue;
            char *sub = path_join(locks, e0->d_name);
            DIR *d1 = opendir(sub);
            if (d1) {
                struct dirent *e1;
                while ((e1 = readdir(d1)) != NULL) {
                    if (e1->d_name[0] == '.') continue;
                    char *p = path_join(sub, e1->d_name);
                    struct stat st;
                    if (lstat(p, &st) == 0 && now - stat_mtime_ns(&st) > (int64_t)3600 * 1000000000) {
                        int fd = open(p, O_RDWR | O_CLOEXEC);
                        if (fd >= 0) {
                            if (flock(fd, LOCK_EX | LOCK_NB) == 0) unlink(p);
                            close(fd);
                        }
                    }
                    free(p);
                }
                closedir(d1);
            }
            free(sub);
        }
        closedir(d0);
    }
    free(locks);
}

struct gc_result {
    size_t entries, evicted;
    uint64_t before, after, freed;
};

static int run_gc(uint64_t target, bool block, struct gc_result *res)
{
    memset(res, 0, sizeof *res);
    if (mkdir_p(cfg.data) < 0) return -1;
    char *lockpath = data_path("gc.lock");
    int lfd = open(lockpath, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    free(lockpath);
    if (lfd < 0) return -1;
    while (flock(lfd, block ? LOCK_EX : LOCK_EX | LOCK_NB) < 0) {
        if (errno == EINTR) continue;
        close(lfd);
        return 1; /* another gc is running */
    }
    sweep_scratch();
    size_t n;
    uint64_t total;
    struct entry *v = list_entries(&n, &total);
    res->entries = n;
    res->before = total;
    qsort(v, n, sizeof *v, cmp_last_use);
    for (size_t i = 0; i < n && total > target; i++) {
        if (retire(v[i].path) == 0) {
            total -= v[i].bytes;
            res->freed += v[i].bytes;
            res->evicted++;
        }
    }
    res->after = total;
    free_entries(v, n);
    stats_set_size((int64_t)total);
    log_event("gc: %zu entries, evicted %zu, %llu -> %llu bytes (target %llu)", res->entries, res->evicted,
              (unsigned long long)res->before, (unsigned long long)res->after, (unsigned long long)target);
    close(lfd);
    return 0;
}

/* Called after storing an entry: if the running size estimate exceeds the limit, evict down to
 * 80% of it in a detached background process so the compile that triggered it is not delayed. */
void maybe_spawn_gc(void)
{
    int64_t vals[ST_COUNT];
    stats_read(vals);
    if (vals[ST_STORED_BYTES] <= 0 || (uint64_t)vals[ST_STORED_BYTES] <= cfg.max_size) return;
    pid_t pid = fork();
    if (pid != 0) return; /* parent (or fork failure): carry on */
    setsid();
    int devnull = open("/dev/null", O_RDWR);
    if (devnull >= 0) {
        dup2(devnull, STDIN_FILENO);
        dup2(devnull, STDOUT_FILENO);
        dup2(devnull, STDERR_FILENO);
        if (devnull > STDERR_FILENO) close(devnull);
    }
    struct gc_result r;
    run_gc(cfg.max_size / 10 * 8, false, &r);
    _exit(0);
}

/* ---------------------------------------------------------------------------- subcommands */

int cmd_stats(bool raw)
{
    int64_t v[ST_COUNT];
    stats_read(v);
    size_t n;
    uint64_t total;
    struct entry *ents = list_entries(&n, &total);
    free_entries(ents, n);
    if (raw) {
        /* machine-readable: one "name value" pair per line */
        for (int i = 0; i < ST_COUNT; i++) printf("%s %lld\n", stat_names[i], (long long)v[i]);
        printf("entries %zu\ncache_bytes %llu\nmax_size %llu\ndir %s\n", n, (unsigned long long)total,
               (unsigned long long)cfg.max_size, cfg.dir);
        return 0;
    }

    int64_t hits = v[ST_HIT] + v[ST_HIT_COALESCED];
    int64_t misses = v[ST_MISS] + v[ST_MISS_UNSTORED];
    int64_t lookups = hits + misses;
    char size[32], max[32], saved[48], spent[48];
    format_size(total, size);
    format_size(cfg.max_size, max);
    format_duration_ms((double)v[ST_SAVED_MS], saved);
    format_duration_ms((double)v[ST_COMPILE_MS], spent);

    printf("leancc %s statistics\n", LEANCC_VERSION);
    printf("  cache directory       %s\n", cfg.dir);
    printf("  cacheable calls       %lld\n", (long long)lookups);
    if (lookups)
        printf("    hits                %lld  (%.1f%%)\n", (long long)hits, 100.0 * (double)hits / (double)lookups);
    else
        printf("    hits                0\n");
    printf("      coalesced         %lld  (waited for a concurrent compile of the same key)\n",
           (long long)v[ST_HIT_COALESCED]);
    printf("    misses              %lld", (long long)misses);
    if (v[ST_MISS_UNSTORED]) printf("  (%lld could not be stored)", (long long)v[ST_MISS_UNSTORED]);
    printf("\n");
    if (v[ST_MISS_LOCATED])
        printf("      location-specific %lld  (artifacts embed their source path, e.g. persisted linter\n"
               "                        warnings: shared within one worktree only, see LEANCC_RELATIVE_PATHS)\n",
               (long long)v[ST_MISS_LOCATED]);
    printf("  bypassed              %lld", (long long)v[ST_BYPASS]);
    if (v[ST_BYPASS])
        printf("  (no --setup: %lld, IO in source: %lld, unsupported flags: %lld, other: %lld)",
               (long long)v[ST_BYPASS_NOSETUP], (long long)v[ST_BYPASS_IO], (long long)v[ST_BYPASS_ARGS],
               (long long)(v[ST_BYPASS] - v[ST_BYPASS_NOSETUP] - v[ST_BYPASS_IO] - v[ST_BYPASS_ARGS]));
    printf("\n");
    printf("  errors                %lld  (compile failed: %lld, internal: %lld)\n",
           (long long)(v[ST_COMPILE_ERROR] + v[ST_INTERNAL_ERROR]), (long long)v[ST_COMPILE_ERROR],
           (long long)v[ST_INTERNAL_ERROR]);
    printf("  compile time saved    %s\n", saved);
    printf("  compile time on miss  %s\n", spent);
    if (hits) printf("  avg hit latency       %.2f ms\n", (double)v[ST_HIT_US] / 1000.0 / (double)hits);
    else printf("  avg hit latency       -\n");
    printf("  cache size            %s / %s (%.1f%%), %zu entries\n", size, max,
           cfg.max_size ? 100.0 * (double)total / (double)cfg.max_size : 0.0, n);
    return 0;
}

int cmd_zero_stats(void)
{
    stats_zero();
    printf("leancc: statistics zeroed\n");
    return 0;
}

int cmd_gc(int argc, char **argv)
{
    uint64_t target = cfg.max_size;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i], *val = NULL;
        if (!strcmp(a, "--max-size") && i + 1 < argc) val = argv[++i];
        else if (!strncmp(a, "--max-size=", 11)) val = a + 11;
        else die("gc: unknown argument '%s' (usage: leancc gc [--max-size SIZE])", a);
        if (!parse_size(val, &target)) die("gc: invalid size '%s' (examples: 500M, 20G, 1073741824)", val);
    }
    struct gc_result r;
    if (run_gc(target, true, &r) < 0) die("gc: cannot use cache directory %s: %s", cfg.data, strerror(errno));
    char before[32], after[32], freed[32], tgt[32];
    format_size(r.before, before);
    format_size(r.after, after);
    format_size(r.freed, freed);
    format_size(target, tgt);
    printf("leancc: gc evicted %zu of %zu entries (%s); cache size %s -> %s (target %s)\n", r.evicted,
           r.entries, freed, before, after, tgt);
    return 0;
}

int cmd_clean(void)
{
    size_t n;
    uint64_t total;
    struct entry *v = list_entries(&n, &total);
    free_entries(v, n);
    char *objects = data_path("objects");
    int rc = retire(objects);
    free(objects);
    char *digests = data_path("digests");
    unlink(digests);
    free(digests);
    char *compilers = data_path("compilers");
    rm_rf(compilers);
    free(compilers);
    sweep_scratch();
    stats_set_size(0);
    char size[32];
    format_size(total, size);
    if (rc) {
        warnmsg("clean: could not remove everything under %s", cfg.data);
        return 1;
    }
    printf("leancc: removed %zu cache entries (%s) from %s\n", n, size, cfg.dir);
    return 0;
}
