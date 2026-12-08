/*
 * leancc -- small portable helpers: buffers, paths, files, time.
 *
 * Copyright (c) 2026 Andrew Pullin
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */
#include "leancc.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#if defined(__APPLE__)
#  include <mach-o/dyld.h>
#endif

#ifndef PATH_MAX
#  define PATH_MAX 4096
#endif

/* ------------------------------------------------------------------------- errors / memory */

static void vmsg(const char *kind, const char *fmt, va_list ap)
{
    char line[4096];
    int n = snprintf(line, sizeof line, "leancc: %s", kind);
    if (n < 0) n = 0;
    if ((size_t)n < sizeof line) vsnprintf(line + n, sizeof line - (size_t)n, fmt, ap);
    size_t len = strlen(line);
    if (len + 1 < sizeof line) line[len++] = '\n';
    (void)write_all(STDERR_FILENO, line, len);
}

void die(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vmsg("error: ", fmt, ap);
    va_end(ap);
    exit(125);
}

void warnmsg(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vmsg("warning: ", fmt, ap);
    va_end(ap);
}

void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) die("out of memory");
    return p;
}

void *xcalloc(size_t n, size_t m)
{
    void *p = calloc(n ? n : 1, m ? m : 1);
    if (!p) die("out of memory");
    return p;
}

void *xrealloc(void *p, size_t n)
{
    p = realloc(p, n ? n : 1);
    if (!p) die("out of memory");
    return p;
}

char *xstrdup(const char *s) { return xstrndup(s, strlen(s)); }

char *xstrndup(const char *s, size_t n)
{
    char *p = xmalloc(n + 1);
    memcpy(p, s, n);
    p[n] = 0;
    return p;
}

char *xasprintf(const char *fmt, ...)
{
    strbuf sb;
    sb_init(&sb);
    va_list ap;
    va_start(ap, fmt);
    char tmp[512];
    va_list ap2;
    va_copy(ap2, ap);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    if (n < 0) die("formatting failed");
    if ((size_t)n < sizeof tmp) {
        sb_putn(&sb, tmp, (size_t)n);
    } else {
        char *big = xmalloc((size_t)n + 1);
        vsnprintf(big, (size_t)n + 1, fmt, ap2);
        sb_putn(&sb, big, (size_t)n);
        free(big);
    }
    va_end(ap2);
    va_end(ap);
    return sb.buf;
}

/* ------------------------------------------------------------------------------- strbuf */

void sb_init(strbuf *sb)
{
    sb->cap = 256;
    sb->len = 0;
    sb->buf = xmalloc(sb->cap);
    sb->buf[0] = 0;
}

static void sb_reserve(strbuf *sb, size_t extra)
{
    if (sb->len + extra + 1 <= sb->cap) return;
    size_t cap = sb->cap * 2;
    while (cap < sb->len + extra + 1) cap *= 2;
    sb->buf = xrealloc(sb->buf, cap);
    sb->cap = cap;
}

void sb_putn(strbuf *sb, const void *data, size_t n)
{
    sb_reserve(sb, n);
    memcpy(sb->buf + sb->len, data, n);
    sb->len += n;
    sb->buf[sb->len] = 0;
}

void sb_puts(strbuf *sb, const char *s) { sb_putn(sb, s, strlen(s)); }
void sb_putc(strbuf *sb, char c) { sb_putn(sb, &c, 1); }

void sb_printf(strbuf *sb, const char *fmt, ...)
{
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    char tmp[512];
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    if (n < 0) die("formatting failed");
    if ((size_t)n < sizeof tmp) {
        sb_putn(sb, tmp, (size_t)n);
    } else {
        sb_reserve(sb, (size_t)n);
        vsnprintf(sb->buf + sb->len, (size_t)n + 1, fmt, ap2);
        sb->len += (size_t)n;
    }
    va_end(ap2);
    va_end(ap);
}

void sb_free(strbuf *sb)
{
    free(sb->buf);
    sb->buf = NULL;
    sb->len = sb->cap = 0;
}

/* --------------------------------------------------------------------------------- files */

int write_all(int fd, const void *data, size_t len)
{
    const char *p = data;
    while (len > 0) {
        ssize_t w = write(fd, p, len);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        p += w;
        len -= (size_t)w;
    }
    return 0;
}

char *read_file(const char *path, size_t *len)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd, &st) < 0) {
        int e = errno;
        close(fd);
        errno = e;
        return NULL;
    }
    size_t cap = (st.st_size > 0 ? (size_t)st.st_size : 4096) + 1, n = 0;
    char *buf = xmalloc(cap);
    for (;;) {
        if (n + 1 >= cap) {
            cap *= 2;
            buf = xrealloc(buf, cap);
        }
        ssize_t r = read(fd, buf + n, cap - n - 1);
        if (r < 0) {
            if (errno == EINTR) continue;
            int e = errno;
            free(buf);
            close(fd);
            errno = e;
            return NULL;
        }
        if (r == 0) break;
        n += (size_t)r;
    }
    close(fd);
    buf[n] = 0;
    if (len) *len = n;
    return buf;
}

static unsigned tmp_counter;

/* Temporary sibling of `path`, unique per process and call. */
static char *tmp_sibling(const char *path)
{
    return xasprintf("%s.leancc.%ld.%u.tmp", path, (long)getpid(), tmp_counter++);
}

int write_file_atomic(const char *path, const void *data, size_t len)
{
    char *tmp = tmp_sibling(path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
    if (fd < 0) {
        free(tmp);
        return -1;
    }
    int rc = write_all(fd, data, len);
    if (close(fd) < 0) rc = -1;
    if (rc == 0 && rename(tmp, path) < 0) rc = -1;
    if (rc != 0) {
        int e = errno;
        unlink(tmp);
        errno = e;
    }
    free(tmp);
    return rc;
}

int mkdir_p(const char *path)
{
    struct stat st;
    if (stat(path, &st) == 0) return S_ISDIR(st.st_mode) ? 0 : (errno = ENOTDIR, -1);
    char *tmp = xstrdup(path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p != '/') continue;
        *p = 0;
        if (mkdir(tmp, 0777) < 0 && errno != EEXIST) {
            int e = errno;
            free(tmp);
            errno = e;
            return -1;
        }
        *p = '/';
    }
    int rc = (mkdir(tmp, 0777) == 0 || errno == EEXIST) ? 0 : -1;
    free(tmp);
    return rc;
}

int rm_rf(const char *path)
{
    struct stat st;
    if (lstat(path, &st) < 0) return errno == ENOENT ? 0 : -1;
    if (!S_ISDIR(st.st_mode)) return unlink(path) < 0 && errno != ENOENT ? -1 : 0;
    DIR *d = opendir(path);
    int rc = 0;
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char *child = path_join(path, e->d_name);
            if (rm_rf(child) < 0) rc = -1;
            free(child);
        }
        closedir(d);
    }
    if (rmdir(path) < 0 && errno != ENOENT) rc = -1;
    return rc;
}

/* Copy `src` to `dst` through a temporary sibling and rename(2): `dst` is replaced atomically,
 * never written in place, so a hard-linked or mmap'ed old `dst` is left untouched. */
int copy_file_atomic(const char *src, const char *dst, struct stat *dst_st)
{
    int in = open(src, O_RDONLY | O_CLOEXEC);
    if (in < 0) return -1;
    char *tmp = NULL;
    int out = -1;
    for (int attempt = 0; attempt < 8 && out < 0; attempt++) {
        free(tmp);
        tmp = tmp_sibling(dst);
        out = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
        if (out < 0 && errno != EEXIST) break;
    }
    if (out < 0) {
        int e = errno;
        close(in);
        free(tmp);
        errno = e;
        return -1;
    }
    int rc = 0;
    bool done = false;
#if defined(__linux__)
    /* copy_file_range: in-kernel copy, reflink on btrfs/xfs; falls back below if unsupported. */
    for (;;) {
        ssize_t n = copy_file_range(in, NULL, out, NULL, (size_t)1 << 30, 0);
        if (n > 0) continue;
        if (n == 0) {
            done = true;
            break;
        }
        if (errno == EINTR) continue;
        if (errno == ENOSYS || errno == EXDEV || errno == EINVAL || errno == EOPNOTSUPP ||
            errno == EPERM || errno == ETXTBSY) {
            /* Nothing has been written yet only if the output is still empty; restart cleanly. */
            if (lseek(in, 0, SEEK_SET) < 0 || ftruncate(out, 0) < 0 || lseek(out, 0, SEEK_SET) < 0)
                rc = -1;
            break;
        }
        rc = -1;
        break;
    }
#endif
    if (rc == 0 && !done) {
        static char buf[1 << 17];
        for (;;) {
            ssize_t r = read(in, buf, sizeof buf);
            if (r < 0) {
                if (errno == EINTR) continue;
                rc = -1;
                break;
            }
            if (r == 0) break;
            if (write_all(out, buf, (size_t)r) < 0) {
                rc = -1;
                break;
            }
        }
    }
    struct stat tst;
    if (rc == 0 && fstat(out, &tst) < 0) rc = -1;
    if (close(out) < 0) rc = -1;
    close(in);
    if (rc == 0 && rename(tmp, dst) < 0) rc = -1;
    if (rc == 0 && dst_st) {
        /* rename(2) may bump ctime, so stat the final name (and make sure it is our inode). */
        if (stat(dst, dst_st) < 0 || dst_st->st_ino != tst.st_ino || dst_st->st_dev != tst.st_dev)
            memset(dst_st, 0, sizeof *dst_st);
    }
    if (rc != 0) {
        int e = errno;
        unlink(tmp);
        errno = e;
    }
    free(tmp);
    return rc;
}

bool is_regular_file(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

bool is_executable_file(const char *path)
{
    return is_regular_file(path) && access(path, X_OK) == 0;
}

/* --------------------------------------------------------------------------------- paths */

const char *path_basename(const char *path)
{
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

char *path_dirname(const char *path)
{
    const char *s = strrchr(path, '/');
    if (!s) return xstrdup(".");
    if (s == path) return xstrdup("/");
    return xstrndup(path, (size_t)(s - path));
}

char *path_join(const char *a, const char *b)
{
    size_t la = strlen(a);
    if (la > 0 && a[la - 1] == '/') return xasprintf("%s%s", a, b);
    return xasprintf("%s/%s", a, b);
}

char *path_absolute(const char *path)
{
    strbuf in;
    sb_init(&in);
    if (path[0] != '/') {
        char cwd[PATH_MAX];
        if (!getcwd(cwd, sizeof cwd)) {
            sb_free(&in);
            return xstrdup(path);
        }
        sb_puts(&in, cwd);
        sb_putc(&in, '/');
    }
    sb_puts(&in, path);
    /* collapse "//", "/./" and "/x/../" lexically */
    char **parts = xcalloc(in.len + 1, sizeof(char *));
    size_t np = 0;
    for (char *tok = strtok(in.buf, "/"); tok; tok = strtok(NULL, "/")) {
        if (!strcmp(tok, ".")) continue;
        if (!strcmp(tok, "..")) {
            if (np) np--;
            continue;
        }
        parts[np++] = tok;
    }
    strbuf out;
    sb_init(&out);
    if (np == 0) sb_putc(&out, '/');
    for (size_t i = 0; i < np; i++) {
        sb_putc(&out, '/');
        sb_puts(&out, parts[i]);
    }
    free(parts);
    sb_free(&in);
    return out.buf;
}

bool path_has_prefix_dir(const char *path, const char *dir)
{
    size_t n = strlen(dir);
    while (n > 1 && dir[n - 1] == '/') n--;
    if (strncmp(path, dir, n) != 0) return false;
    return path[n] == '/' || (n == 1 && dir[0] == '/');
}

char *find_in_path(const char *name, const char *skip_realpath)
{
    if (strchr(name, '/')) return is_executable_file(name) ? xstrdup(name) : NULL;
    const char *p = getenv("PATH");
    if (!p || !*p) p = "/usr/local/bin:/usr/bin:/bin";
    char *copy = xstrdup(p), *save = NULL, *found = NULL;
    for (char *dir = strtok_r(copy, ":", &save); dir && !found; dir = strtok_r(NULL, ":", &save)) {
        char *cand = path_join(*dir ? dir : ".", name);
        if (is_executable_file(cand)) {
            bool skip = false;
            if (skip_realpath) {
                char *rp = realpath(cand, NULL);
                skip = rp && !strcmp(rp, skip_realpath);
                free(rp);
            }
            if (!skip) {
                found = cand;
                continue;
            }
        }
        free(cand);
    }
    free(copy);
    return found;
}

char *self_exe_path(void)
{
#if defined(__linux__)
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n > 0) {
        buf[n] = 0;
        return xstrdup(buf);
    }
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(NULL, &size);
    char *buf = xmalloc(size + 1);
    if (_NSGetExecutablePath(buf, &size) == 0) {
        char *rp = realpath(buf, NULL);
        free(buf);
        if (rp) return rp;
    } else {
        free(buf);
    }
#endif
    return NULL;
}

/* ---------------------------------------------------------------------------------- time */

int64_t mono_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

int64_t wall_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

#if defined(__APPLE__)
#  define ST_MTIM(s) ((s)->st_mtimespec)
#  define ST_CTIM(s) ((s)->st_ctimespec)
#else
#  define ST_MTIM(s) ((s)->st_mtim)
#  define ST_CTIM(s) ((s)->st_ctim)
#endif

int64_t stat_mtime_ns(const struct stat *st)
{
    return (int64_t)ST_MTIM(st).tv_sec * 1000000000 + ST_MTIM(st).tv_nsec;
}

int64_t stat_ctime_ns(const struct stat *st)
{
    return (int64_t)ST_CTIM(st).tv_sec * 1000000000 + ST_CTIM(st).tv_nsec;
}

uint64_t stat_disk_bytes(const struct stat *st)
{
    uint64_t blocks = (uint64_t)st->st_blocks * 512u;
    return blocks ? blocks : (uint64_t)(st->st_size > 0 ? st->st_size : 0);
}

int set_mtime_now(const char *path) { return utimensat(AT_FDCWD, path, NULL, 0); }

/* ------------------------------------------------------------------------------- misc */

uint64_t fnv1a64(const void *data, size_t n, uint64_t seed)
{
    const unsigned char *p = data;
    uint64_t h = 0xcbf29ce484222325ULL ^ seed;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}

void hex_encode(const uint8_t *in, size_t n, char *out)
{
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[2 * i] = digits[in[i] >> 4];
        out[2 * i + 1] = digits[in[i] & 15];
    }
    out[2 * n] = 0;
}

/* "123", "512K", "750M", "20G", "1.5T" (binary multiples; an optional "i"/"B" suffix is accepted). */
bool parse_size(const char *s, uint64_t *out)
{
    char *end = NULL;
    errno = 0;
    double v = strtod(s, &end);
    if (errno || end == s || v < 0) return false;
    double mul = 1;
    switch (toupper((unsigned char)*end)) {
    case 0: break;
    case 'K': mul = 1024.0; end++; break;
    case 'M': mul = 1024.0 * 1024; end++; break;
    case 'G': mul = 1024.0 * 1024 * 1024; end++; break;
    case 'T': mul = 1024.0 * 1024 * 1024 * 1024; end++; break;
    case 'B': end++; break;
    default: return false;
    }
    if (*end == 'i') end++;
    if (*end == 'B' || *end == 'b') end++;
    if (*end) return false;
    double bytes = v * mul;
    if (bytes > 1.8e19) return false;
    *out = (uint64_t)bytes;
    return true;
}

void format_size(uint64_t bytes, char out[32])
{
    const char *unit[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    double v = (double)bytes;
    int u = 0;
    while (v >= 1024 && u < 4) {
        v /= 1024;
        u++;
    }
    if (u == 0) snprintf(out, 32, "%llu B", (unsigned long long)bytes);
    else snprintf(out, 32, "%.1f %s", v, unit[u]);
}

void format_duration_ms(double ms, char out[48])
{
    if (ms < 1000) {
        snprintf(out, 48, "%.0f ms", ms);
    } else if (ms < 60000) {
        snprintf(out, 48, "%.1f s", ms / 1000);
    } else {
        long long s = (long long)(ms / 1000 + 0.5);
        if (s < 3600) snprintf(out, 48, "%lldm %02llds", s / 60, s % 60);
        else snprintf(out, 48, "%lldh %02lldm %02llds", s / 3600, (s / 60) % 60, s % 60);
    }
}

bool env_flag(const char *name)
{
    const char *v = getenv(name);
    if (!v) return false;
    return !strcmp(v, "1") || !strcasecmp(v, "true") || !strcasecmp(v, "yes") || !strcasecmp(v, "on");
}
