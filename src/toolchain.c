/*
 * leancc -- locating the real Lean toolchain, compiler identity, and the `leancc lake` overlay.
 *
 * `leancc lake ...` resolves the project's toolchain exactly as elan would (`lean --print-prefix`
 * in the current directory), materialises a tiny overlay sysroot
 *
 *     $LEANCC_DIR/sysroots/<toolchain>-<id>/
 *         bin/lean   -> leancc                (everything else in bin/ links to the real toolchain)
 *         lib, include, share, src, ...       -> real toolchain
 *         etc/real_lean                       path of the real `lean`
 *         etc/compiler_id                     identity + the files it was derived from
 *
 * and execs the toolchain's own `lake` with LAKE_OVERRIDE_LEAN=1 LEAN_SYSROOT=<overlay>. Lake then
 * runs `<overlay>/bin/lean` for every module, which is leancc in wrapper mode.
 *
 * Copyright (c) 2026 Andrew Pullin
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */
#include "leancc.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static char *trim_dup(const char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) n--;
    while (n && (*s == ' ' || *s == '\t')) s++, n--;
    return xstrndup(s, n);
}

static bool has_suffix(const char *s, const char *suf)
{
    size_t n = strlen(s), m = strlen(suf);
    return n >= m && !memcmp(s + n - m, suf, m);
}

/* Run `cmd args...` and return its trimmed stdout (NULL unless it exits 0). */
static char *capture(const char *cmd, char *const argv[])
{
    int pfd[2];
    if (pipe(pfd) < 0) return NULL;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return NULL;
    }
    if (pid == 0) {
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[0]);
        close(pfd[1]);
        execvp(cmd, argv);
        _exit(127);
    }
    close(pfd[1]);
    strbuf out;
    sb_init(&out);
    char buf[4096];
    for (;;) {
        ssize_t r = read(pfd[0], buf, sizeof buf);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        sb_putn(&out, buf, (size_t)r);
    }
    close(pfd[0]);
    int status;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    char *res = NULL;
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) res = trim_dup(out.buf);
    sb_free(&out);
    return res;
}

static char *self_realpath(void)
{
    char *self = self_exe_path();
    if (!self) return NULL;
    char *rp = realpath(self, NULL);
    free(self);
    return rp;
}

/* The installation prefix of a `lean` executable. Real toolchains are recognised by their layout;
 * anything else (e.g. elan's proxy) is asked via `--print-prefix`, which also honours elan's
 * per-directory toolchain selection. */
static char *toolchain_prefix(const char *lean, const char *elan_toolchain)
{
    if (!elan_toolchain) {
        char *rp = realpath(lean, NULL);
        if (rp) {
            char *bin = path_dirname(rp), *root = path_dirname(bin);
            char *so = xasprintf("%s/lib/lean/libleanshared.so", root);
            char *dy = xasprintf("%s/lib/lean/libleanshared.dylib", root);
            bool ok = !strcmp(path_basename(bin), "bin") && (is_regular_file(so) || is_regular_file(dy));
            free(so);
            free(dy);
            free(bin);
            free(rp);
            if (ok) return root;
            free(root);
        }
    }
    char *argv[4];
    int n = 0;
    argv[n++] = (char *)lean;
    if (elan_toolchain) argv[n++] = (char *)elan_toolchain;
    argv[n++] = "--print-prefix";
    argv[n] = NULL;
    char *prefix = capture(lean, argv);
    if (prefix && prefix[0] != '/') {
        free(prefix);
        prefix = NULL;
    }
    return prefix;
}

/* ---------------------------------------------------------------------- compiler identity */

struct strlist {
    char **v;
    size_t n, cap;
};

static void sl_push(struct strlist *l, char *s)
{
    if (l->n == l->cap) l->v = xrealloc(l->v, (l->cap = l->cap ? l->cap * 2 : 16) * sizeof(char *));
    l->v[l->n++] = s;
}

static void sl_free(struct strlist *l)
{
    for (size_t i = 0; i < l->n; i++) free(l->v[i]);
    free(l->v);
    memset(l, 0, sizeof *l);
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* Executable code of the compiler: bin/lean plus the shared libraries it loads. */
static void compiler_binaries(const char *prefix, struct strlist *out)
{
    char *lean = xasprintf("%s/bin/lean", prefix);
    char *rp = realpath(lean, NULL);
    sl_push(out, rp ? rp : xstrdup(lean));
    free(lean);
    char *libdir = xasprintf("%s/lib/lean", prefix);
    DIR *d = opendir(libdir);
    if (d) {
        struct dirent *e;
        size_t first = out->n;
        while ((e = readdir(d)) != NULL) {
            if (strncmp(e->d_name, "lib", 3) != 0) continue;
            if (!strstr(e->d_name, ".so") && !has_suffix(e->d_name, ".dylib")) continue;
            char *p = path_join(libdir, e->d_name);
            if (is_regular_file(p)) sl_push(out, p);
            else free(p);
        }
        closedir(d);
        qsort(out->v + first, out->n - first, sizeof(char *), cmp_str);
    }
    free(libdir);
}

static void hash_stat_sig(sha256_ctx *c, const char *path)
{
    struct stat st;
    char line[PATH_MAX + 160];
    if (stat(path, &st) < 0) {
        snprintf(line, sizeof line, "%s|missing", path);
    } else {
        snprintf(line, sizeof line, "%s|%llu|%llu|%lld|%lld|%lld", path, (unsigned long long)st.st_dev,
                 (unsigned long long)st.st_ino, (long long)st.st_size, (long long)stat_mtime_ns(&st),
                 (long long)stat_ctime_ns(&st));
    }
    sha256_update(c, line, strlen(line) + 1);
}

static void binaries_sig(const struct strlist *bins, char hex[65])
{
    sha256_ctx c;
    uint8_t d[32];
    sha256_init(&c);
    for (size_t i = 0; i < bins->n; i++) hash_stat_sig(&c, bins->v[i]);
    sha256_final(&c, d);
    hex_encode(d, 32, hex);
}

struct libfile {
    char *rel;
    long long size, mtime;
};

static void walk_lib(const char *root, const char *rel, struct libfile **v, size_t *n, size_t *cap)
{
    char *dir = *rel ? path_join(root, rel) : xstrdup(root);
    DIR *d = opendir(dir);
    if (!d) {
        free(dir);
        return;
    }
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        const char *nm = e->d_name;
        if (nm[0] == '.') continue;
        char *crel = *rel ? xasprintf("%s/%s", rel, nm) : xstrdup(nm);
        char *full = path_join(root, crel);
        struct stat st;
        if (stat(full, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                walk_lib(root, crel, v, n, cap);
            } else if (S_ISREG(st.st_mode) && (strstr(nm, ".olean") || has_suffix(nm, ".ir") ||
                                               has_suffix(nm, ".ir.sig"))) {
                if (*n == *cap) *v = xrealloc(*v, (*cap = *cap ? *cap * 2 : 4096) * sizeof **v);
                (*v)[*n].rel = crel;
                (*v)[*n].size = (long long)st.st_size;
                (*v)[*n].mtime = (long long)stat_mtime_ns(&st);
                (*n)++;
                crel = NULL;
            }
        }
        free(full);
        free(crel);
    }
    closedir(d);
    free(dir);
}

static int cmp_libfile(const void *a, const void *b)
{
    return strcmp(((const struct libfile *)a)->rel, ((const struct libfile *)b)->rel);
}

/* Stat-level fingerprint of the toolchain's own .olean/.ir files (Init, Std, Lean, Lake): modules
 * resolved from the toolchain are not listed in Lake's --setup file, so they are covered here. */
static void library_fingerprint(const char *prefix, char hex[65])
{
    char *lib = xasprintf("%s/lib/lean", prefix);
    struct libfile *v = NULL;
    size_t n = 0, cap = 0;
    walk_lib(lib, "", &v, &n, &cap);
    qsort(v, n, sizeof *v, cmp_libfile);
    sha256_ctx c;
    sha256_init(&c);
    for (size_t i = 0; i < n; i++) {
        char line[PATH_MAX + 64];
        int len = snprintf(line, sizeof line, "%s|%lld|%lld", v[i].rel, v[i].size, v[i].mtime);
        sha256_update(&c, line, (size_t)len + 1);
        free(v[i].rel);
    }
    free(v);
    free(lib);
    uint8_t d[32];
    sha256_final(&c, d);
    hex_encode(d, 32, hex);
}

/* Full identity: SHA-256 over the contents of the compiler binaries and the library fingerprint.
 * Memoised under v1/compilers/ by (binary stat signature, library fingerprint). */
static int identity_full(const char *prefix, const struct strlist *bins, const char *sig, char id[65])
{
    char fp[65];
    library_fingerprint(prefix, fp);
    uint8_t d[32];
    char memo_name[65];
    {
        sha256_ctx c;
        sha256_init(&c);
        sha256_update(&c, sig, 64);
        sha256_update(&c, fp, 64);
        sha256_final(&c, d);
        hex_encode(d, 32, memo_name);
    }
    char *memo = data_path("compilers/%s", memo_name);
    size_t len;
    char *cached = read_file(memo, &len);
    if (cached && len >= 64) {
        memcpy(id, cached, 64);
        id[64] = 0;
        free(cached);
        free(memo);
        return 0;
    }
    free(cached);
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, "leancc-compiler-v1", 19);
    for (size_t i = 0; i < bins->n; i++) {
        uint8_t fd[32];
        if (file_digest(bins->v[i], fd) < 0) {
            free(memo);
            return -1;
        }
        const char *rel = path_has_prefix_dir(bins->v[i], prefix) ? bins->v[i] + strlen(prefix) : bins->v[i];
        sha256_update(&c, rel, strlen(rel) + 1);
        sha256_update(&c, fd, 32);
    }
    sha256_update(&c, fp, 64);
    sha256_final(&c, d);
    hex_encode(d, 32, id);
    char *dir = data_path("compilers");
    if (mkdir_p(dir) == 0) write_file_atomic(memo, id, 64);
    free(dir);
    free(memo);
    return 0;
}

static char *render_id_file(const char *id, const char *sig, const struct strlist *bins)
{
    strbuf sb;
    sb_init(&sb);
    sb_printf(&sb, "%s\n%s\n", id, sig);
    for (size_t i = 0; i < bins->n; i++) sb_printf(&sb, "%s\n", bins->v[i]);
    return sb.buf;
}

/* Fast path for overlay invocations: etc/compiler_id records the identity together with the
 * binaries it was computed from; it stays valid while their stat signature is unchanged. */
static int identity_from_overlay(const char *overlay, char id[65])
{
    char *path = xasprintf("%s/etc/compiler_id", overlay);
    char *text = read_file(path, NULL);
    free(path);
    if (!text) return -1;
    int rc = -1;
    char *save = NULL, *line_id = strtok_r(text, "\n", &save), *line_sig = strtok_r(NULL, "\n", &save);
    if (line_id && line_sig && strlen(line_id) == 64 && strlen(line_sig) == 64) {
        struct strlist bins = {0};
        for (char *l = strtok_r(NULL, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) sl_push(&bins, xstrdup(l));
        char sig[65];
        binaries_sig(&bins, sig);
        if (bins.n && !strcmp(sig, line_sig)) {
            memcpy(id, line_id, 65);
            rc = 0;
        }
        sl_free(&bins);
    }
    free(text);
    return rc;
}

int compiler_identity(const char *real_lean, const char *overlay, char id[65])
{
    if (overlay && identity_from_overlay(overlay, id) == 0) return 0;
    char *prefix = toolchain_prefix(real_lean, NULL);
    if (!prefix) return -1;
    struct strlist bins = {0};
    compiler_binaries(prefix, &bins);
    char sig[65];
    binaries_sig(&bins, sig);
    int rc = identity_full(prefix, &bins, sig, id);
    if (rc == 0 && overlay) {
        char *path = xasprintf("%s/etc/compiler_id", overlay);
        char *text = render_id_file(id, sig, &bins);
        write_file_atomic(path, text, strlen(text));
        free(text);
        free(path);
    }
    sl_free(&bins);
    free(prefix);
    return rc;
}

/* --------------------------------------------------------------------- wrapper resolution */

int resolve_real_lean(const char *argv0, char **real_lean, char **overlay)
{
    *real_lean = NULL;
    *overlay = NULL;
    char *self = self_realpath();
    const char *env = getenv("LEANCC_REAL_LEAN");
    if (env && *env) {
        *real_lean = xstrdup(env);
    } else {
        /* invoked as <overlay>/bin/lean? */
        char *inv = strchr(argv0, '/') ? xstrdup(argv0) : find_in_path(argv0, NULL);
        if (inv) {
            char *bin = path_dirname(inv);
            char *etc = xasprintf("%s/../etc/real_lean", bin);
            char *text = read_file(etc, NULL);
            if (text) {
                *real_lean = trim_dup(text);
                char *root = xasprintf("%s/..", bin);
                *overlay = path_absolute(root);
                free(root);
                free(text);
            }
            free(etc);
            free(bin);
            free(inv);
        }
        if (!*real_lean) *real_lean = find_in_path("lean", self);
    }
    int rc = 0;
    if (!*real_lean) {
        warnmsg("cannot find the real `lean` (set LEANCC_REAL_LEAN or use `leancc lake ...`)");
        rc = -1;
    } else if (self) {
        char *rp = realpath(*real_lean, NULL);
        if (rp && !strcmp(rp, self)) {
            warnmsg("the real compiler resolves to leancc itself (%s); refusing to recurse", *real_lean);
            rc = -1;
        }
        free(rp);
    }
    free(self);
    return rc;
}

/* The toolchain binary to run for a cached compile (never a launcher such as elan's proxy). */
char *toolchain_lean(const char *real_lean)
{
    char *prefix = toolchain_prefix(real_lean, NULL);
    if (!prefix) return NULL;
    char *lean = xasprintf("%s/bin/lean", prefix);
    free(prefix);
    return lean;
}

/* --------------------------------------------------------------------------- overlay sysroot */

static bool overlay_valid(const char *dir, const char *self, const char *real_lean)
{
    char buf[PATH_MAX];
    char *link = xasprintf("%s/bin/lean", dir);
    ssize_t n = readlink(link, buf, sizeof buf - 1);
    free(link);
    if (n <= 0) return false;
    buf[n] = 0;
    if (strcmp(buf, self)) return false;
    char *etc = xasprintf("%s/etc/real_lean", dir);
    char *text = read_file(etc, NULL);
    free(etc);
    if (!text) return false;
    char *t = trim_dup(text);
    bool ok = !strcmp(t, real_lean);
    free(t);
    free(text);
    return ok;
}

static int link_children(const char *from, const char *to, const char *skip1, const char *skip2)
{
    DIR *d = opendir(from);
    if (!d) return -1;
    int rc = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if ((skip1 && !strcmp(e->d_name, skip1)) || (skip2 && !strcmp(e->d_name, skip2))) continue;
        char *src = path_join(from, e->d_name), *dst = path_join(to, e->d_name);
        if (symlink(src, dst) < 0) rc = -1;
        free(src);
        free(dst);
    }
    closedir(d);
    return rc;
}

static char *ensure_overlay(const char *prefix, const char *real_lean, const char *self, const char *id)
{
    uint8_t d[32];
    char hex[65];
    {
        sha256_ctx c;
        sha256_init(&c);
        sha256_update(&c, id, 65);
        sha256_update(&c, prefix, strlen(prefix) + 1);
        sha256_update(&c, self, strlen(self) + 1);
        sha256_final(&c, d);
        hex_encode(d, 32, hex);
    }
    char *root = xasprintf("%s/sysroots", cfg.dir);
    char *dir = xasprintf("%s/%s-%.16s", root, path_basename(prefix), hex);
    if (overlay_valid(dir, self, real_lean)) {
        free(root);
        return dir;
    }
    if (mkdir_p(root) < 0) die("cannot create %s: %s", root, strerror(errno));
    static unsigned seq;
    char *tmp = xasprintf("%s/.tmp.%ld.%u", root, (long)getpid(), seq++);
    char *tbin = path_join(tmp, "bin"), *tetc = path_join(tmp, "etc");
    char *rbin = path_join(prefix, "bin");
    if (mkdir(tmp, 0777) < 0 || mkdir(tbin, 0777) < 0 || mkdir(tetc, 0777) < 0 ||
        link_children(prefix, tmp, "bin", "etc") < 0 || link_children(rbin, tbin, "lean", NULL) < 0)
        die("cannot create overlay sysroot in %s: %s", tmp, strerror(errno));
    char *lean_link = path_join(tbin, "lean");
    if (symlink(self, lean_link) < 0) die("cannot create %s: %s", lean_link, strerror(errno));
    char *real_file = path_join(tetc, "real_lean");
    char *real_text = xasprintf("%s\n", real_lean);
    if (write_file_atomic(real_file, real_text, strlen(real_text)) < 0)
        die("cannot write %s: %s", real_file, strerror(errno));
    if (rename(tmp, dir) < 0) {
        /* Lost a race with a concurrent `leancc lake`, or a stale overlay is in the way. */
        rm_rf(tmp);
        if (!overlay_valid(dir, self, real_lean)) {
            char *stale = xasprintf("%s/.stale.%ld.%u", root, (long)getpid(), seq++);
            if (rename(dir, stale) == 0) rm_rf(stale);
            free(stale);
            free(dir);
            dir = ensure_overlay(prefix, real_lean, self, id);
        }
    }
    free(real_text);
    free(real_file);
    free(lean_link);
    free(rbin);
    free(tetc);
    free(tbin);
    free(tmp);
    free(root);
    return dir;
}

/* Resolve the project's toolchain and materialise its overlay. `elan_tc` is a "+toolchain"
 * argument (or NULL). Fills real lean, prefix and overlay path. */
static void prepare(const char *elan_tc, char **real_lean, char **prefix, char **overlay)
{
    char *self = self_realpath();
    if (!self) die("cannot determine the path of the leancc executable");
    const char *env = getenv("LEANCC_REAL_LEAN");
    if (env && *env && !elan_tc) {
        *prefix = toolchain_prefix(env, NULL);
        if (!*prefix) die("LEANCC_REAL_LEAN=%s is not a Lean toolchain binary", env);
    } else {
        char *lean = find_in_path("lean", self);
        if (!lean) die("cannot find `lean` on PATH (install elan: https://github.com/leanprover/elan)");
        *prefix = toolchain_prefix(lean, elan_tc);
        if (!*prefix) die("`%s%s%s --print-prefix` failed", lean, elan_tc ? " " : "", elan_tc ? elan_tc : "");
        free(lean);
    }
    *real_lean = xasprintf("%s/bin/lean", *prefix);
    char *rp = realpath(*real_lean, NULL);
    if (!rp) die("no lean executable at %s", *real_lean);
    if (!strcmp(rp, self)) die("%s resolves to leancc itself", *real_lean);
    free(*real_lean);
    *real_lean = rp;

    char id[65];
    struct strlist bins = {0};
    compiler_binaries(*prefix, &bins);
    char sig[65];
    binaries_sig(&bins, sig);
    if (identity_full(*prefix, &bins, sig, id) < 0) die("cannot fingerprint the toolchain at %s", *prefix);
    *overlay = ensure_overlay(*prefix, *real_lean, self, id);
    char *idpath = xasprintf("%s/etc/compiler_id", *overlay);
    char *text = render_id_file(id, sig, &bins);
    size_t oldlen;
    char *old = read_file(idpath, &oldlen);
    if (!old || strcmp(old, text)) write_file_atomic(idpath, text, strlen(text));
    free(old);
    free(text);
    free(idpath);
    sl_free(&bins);
    free(self);
}

int cmd_lake(int argc, char **argv)
{
    /* argv[0] == "lake" */
    const char *elan_tc = (argc > 1 && argv[1][0] == '+') ? argv[1] : NULL;
    char *real_lean, *prefix, *overlay;
    prepare(elan_tc, &real_lean, &prefix, &overlay);
    char *lake = xasprintf("%s/bin/lake", prefix);
    if (!is_executable_file(lake)) {
        free(lake);
        lake = find_in_path("lake", NULL);
        if (!lake) die("cannot find `lake` next to %s or on PATH", real_lean);
    }
    char *lean = xasprintf("%s/bin/lean", overlay);
    setenv("LAKE_OVERRIDE_LEAN", "1", 1);
    setenv("LEAN_SYSROOT", overlay, 1);
    setenv("LEAN", lean, 1);
    setenv("LEANCC_DIR", cfg.dir, 1);
    unsetenv("LEANCC_REAL_LEAN"); /* the overlay records it; do not let it leak into nested tools */
    char **nargv = xcalloc((size_t)argc + 1, sizeof(char *));
    int n = 0;
    nargv[n++] = lake;
    for (int i = elan_tc ? 2 : 1; i < argc; i++) nargv[n++] = argv[i];
    nargv[n] = NULL;
    log_event("lake: toolchain %s via overlay %s", prefix, overlay);
    execv(lake, nargv);
    die("cannot execute %s: %s", lake, strerror(errno));
}

static void shell_quote(const char *s)
{
    putchar('\'');
    for (; *s; s++) {
        if (*s == '\'') fputs("'\\''", stdout);
        else putchar(*s);
    }
    putchar('\'');
}

int cmd_env(int argc, char **argv)
{
    const char *elan_tc = (argc > 1 && argv[1][0] == '+') ? argv[1] : NULL;
    char *real_lean, *prefix, *overlay;
    prepare(elan_tc, &real_lean, &prefix, &overlay);
    char *lean = xasprintf("%s/bin/lean", overlay);
    printf("export LAKE_OVERRIDE_LEAN=1\nexport LEAN_SYSROOT=");
    shell_quote(overlay);
    printf("\nexport LEAN=");
    shell_quote(lean);
    printf("\nexport LEANCC_DIR=");
    shell_quote(cfg.dir);
    printf("\n");
    return 0;
}
