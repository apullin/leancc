/*
 * leancc -- compiler-wrapper mode.
 *
 * Every `lean` invocation is classified:
 *   - not a module build (--version, --server, --run, plain elaboration, ...): exec the real lean;
 *   - a module build that cannot be cached safely: exec the real lean, count it as "bypassed";
 *   - a cacheable module build (`lean F.lean -o F.olean ... --setup F.setup.json`, what Lake runs):
 *     derive the cache key, then replay a hit or compile, store and deliver.
 *
 * Cache key (SHA-256 over length-prefixed fields):
 *   - the compiler identity (contents of bin/lean + its shared libraries + toolchain library);
 *   - every flag in canonical form, with output paths reduced to their file names and the source
 *     and setup paths removed; --plugin/--load-dynlib files by content;
 *   - the source text (absolute source paths are tokenised in the replayed messages instead);
 *   - the --setup JSON, with every string naming an existing file (imported .olean/.ir parts,
 *     dynlibs, plugins) replaced by that file's content digest -- the key is independent of where
 *     the workspace lives, so all worktrees of a project share one set of entries;
 *   - LEAN_PATH (entries below the working directory made relative) and LEAN_MANUAL_ROOT /
 *     LEAN_ABORT_ON_PANIC, which can change messages or exit status.
 *
 * The real compiler runs with its outputs redirected into a private staging directory (one
 * subdirectory per output flag), so every file it writes next to an output -- including the
 * module system's .olean.server/.olean.private/.ir/.ir.sig siblings -- is captured generically.
 * The staging directory becomes the entry by a single rename(2).
 *
 * Copyright (c) 2026 Andrew Pullin
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 */
#include "leancc.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef PATH_MAX
#  define PATH_MAX 4096
#endif

enum { OUT_O, OUT_I, OUT_C, OUT_B, NOUT };
static const char OUT_TAG[NOUT] = {'o', 'i', 'c', 'b'};

/* Placeholder for the source path inside stored compiler output. */
#define SRC_TOKEN "\001leancc:source-path\001"

struct output {
    const char *path;  /* as given on the command line */
    int argi;          /* argv index holding the path */
    size_t prefix_len; /* bytes of argv[argi] before the path ("-o", "--o="), 0 if separate */
};

struct inv {
    int argc;
    char **argv; /* lean arguments (argv[0] excluded) */
    struct output out[NOUT];
    bool has_out;
    const char *src;
    int src_i;        /* argv index of the source file */
    const char *rel_src; /* LEANCC_RELATIVE_PATHS: source path passed to lean (relative to cwd) */
    const char *setup;
    strbuf flags;     /* canonical, location-independent rendering of the flags */
    const char *why;  /* reason this build is not cacheable */
    enum stat_counter why_kind;
};

enum verdict { V_PASS, V_BYPASS, V_CACHE };

enum kind { K_OUT, K_SETUP, K_ROOT, K_VALUE, K_FILE, K_NOCACHE };

static const struct {
    char sh;
    const char *lng;
    enum kind kind;
    int out;
} FLAGS[] = {
    {'o', "o", K_OUT, OUT_O},       {'i', "i", K_OUT, OUT_I},         {'c', "c", K_OUT, OUT_C},
    {'b', "bc", K_OUT, OUT_B},      {0, "setup", K_SETUP, 0},         {'R', "root", K_ROOT, 0},
    {'D', NULL, K_VALUE, 0},        {'s', "tstack", K_VALUE, 0},      {'j', "threads", K_VALUE, 0},
    {'t', "trust", K_VALUE, 0},     {'M', "memory", K_VALUE, 0},      {'T', "timeout", K_VALUE, 0},
    {'E', "error", K_VALUE, 0},     {0, "plugin", K_FILE, 0},         {0, "load-dynlib", K_FILE, 0},
    {0, "incr-save", K_NOCACHE, 0}, {0, "incr-load", K_NOCACHE, 0},   {0, "incr-header-save", K_NOCACHE, 0},
    {0, "debug", K_NOCACHE, 0},
};

/* Options selecting another mode of operation: always passed straight through. */
static const char *const MODE_FLAGS[] = {
    "-h", "--help", "--features", "-v", "--version", "-V", "--short-version", "-g", "--githash",
    "--run", "--stdin", "--server", "--worker", "--deps", "--src-deps", "--deps-json",
    "--print-prefix", "--print-libdir", NULL,
};
/* Argument-less options that influence the result: part of the key. */
static const char *const KEY_FLAGS[] = {"--json", "-q", "--quiet", "-e", NULL};
/* Options whose output is inherently not reproducible (timings): never cached. */
static const char *const NOCACHE_FLAGS[] = {"--profile", "--stats", NULL};

/* Source constructs that can observe the outside world while compiling. */
static const char *const IO_MARKERS[] = {"#eval", "run_cmd", "run_elab", "run_meta", "include_str",
                                         "include_bytes", NULL};

static bool in_list(const char *const *list, const char *s)
{
    for (; *list; list++)
        if (!strcmp(*list, s)) return true;
    return false;
}

static void not_cacheable(struct inv *v, const char *why, enum stat_counter kind)
{
    if (!v->why) {
        v->why = why;
        v->why_kind = kind;
    }
}

/* Match argv[*i] against an option; supports "-oX", "-o X", "--o=X" and "--o X". */
static int match_flag(char sh, const char *lng, int argc, char **argv, int *i, const char **val, size_t *plen)
{
    const char *a = argv[*i];
    if (sh && a[0] == '-' && a[1] == sh) {
        if (a[2] == 0) {
            if (*i + 1 >= argc) return -1;
            *val = argv[++*i];
            *plen = 0;
            return 1;
        }
        *val = a + 2;
        *plen = 2;
        return 1;
    }
    if (lng && a[0] == '-' && a[1] == '-') {
        size_t n = strlen(lng);
        if (!strncmp(a + 2, lng, n)) {
            if (a[2 + n] == 0) {
                if (*i + 1 >= argc) return -1;
                *val = argv[++*i];
                *plen = 0;
                return 1;
            }
            if (a[2 + n] == '=') {
                *val = a + 3 + n;
                *plen = 3 + n;
                return 1;
            }
        }
    }
    return 0;
}

static char *cwd_path(void)
{
    char buf[PATH_MAX];
    return getcwd(buf, sizeof buf) ? xstrdup(buf) : xstrdup("/");
}

/* Paths below the working directory become relative so that worktrees share keys. */
static void put_location_free(strbuf *sb, const char *p, const char *cwd)
{
    char *abs = path_absolute(p);
    if (!strcmp(abs, cwd)) sb_puts(sb, ".");
    else if (path_has_prefix_dir(abs, cwd) && strcmp(cwd, "/")) sb_printf(sb, "./%s", abs + strlen(cwd) + 1);
    else sb_puts(sb, abs);
    free(abs);
}

static enum verdict parse(struct inv *v, const char *cwd)
{
    for (int i = 0; i < v->argc; i++)
        if (in_list(MODE_FLAGS, v->argv[i])) return V_PASS; /* also stops at --run's program args */

    for (int i = 0; i < v->argc; i++) {
        const char *a = v->argv[i];
        if (a[0] != '-' || a[1] == 0) {
            if (v->src) not_cacheable(v, "several input files", ST_BYPASS_ARGS);
            v->src = a;
            v->src_i = i;
            continue;
        }
        if (in_list(KEY_FLAGS, a)) {
            sb_printf(&v->flags, "%s\n", a);
            continue;
        }
        if (in_list(NOCACHE_FLAGS, a)) {
            not_cacheable(v, "timing/statistics output requested", ST_BYPASS_ARGS);
            continue;
        }
        bool matched = false;
        for (size_t f = 0; f < sizeof FLAGS / sizeof FLAGS[0] && !matched; f++) {
            const char *val = NULL;
            size_t plen = 0;
            int r = match_flag(FLAGS[f].sh, FLAGS[f].lng, v->argc, v->argv, &i, &val, &plen);
            if (r == 0) continue;
            matched = true;
            if (r < 0) {
                not_cacheable(v, "option without argument", ST_BYPASS_ARGS);
                break;
            }
            char name[24];
            if (FLAGS[f].sh) snprintf(name, sizeof name, "-%c", FLAGS[f].sh);
            else snprintf(name, sizeof name, "--%s", FLAGS[f].lng);
            switch (FLAGS[f].kind) {
            case K_OUT: {
                struct output *o = &v->out[FLAGS[f].out];
                if (o->path) not_cacheable(v, "repeated output option", ST_BYPASS_ARGS);
                o->path = val;
                o->argi = i;
                o->prefix_len = plen;
                v->has_out = true;
                const char *base = path_basename(val);
                if (!*base || !strcmp(base, ".") || !strcmp(base, ".."))
                    not_cacheable(v, "output path is a directory", ST_BYPASS_ARGS);
                sb_printf(&v->flags, "%s=%s\n", name, base);
                break;
            }
            case K_SETUP:
                if (v->setup) not_cacheable(v, "repeated --setup", ST_BYPASS_ARGS);
                v->setup = val;
                sb_puts(&v->flags, "--setup\n");
                break;
            case K_ROOT:
                sb_printf(&v->flags, "%s=", name);
                put_location_free(&v->flags, val, cwd);
                sb_putc(&v->flags, '\n');
                break;
            case K_VALUE:
                sb_printf(&v->flags, "%s=%s\n", name, val);
                break;
            case K_FILE: {
                /* --plugin=FILE[=INITFN], --load-dynlib=FILE: identified by content */
                const char *eq = (FLAGS[f].lng[0] == 'p') ? strchr(val, '=') : NULL;
                char *file = eq ? xstrndup(val, (size_t)(eq - val)) : xstrdup(val);
                uint8_t d[32];
                char hex[65];
                if (file_digest(file, d) < 0) {
                    not_cacheable(v, "unreadable plugin/dynlib", ST_BYPASS_ARGS);
                } else {
                    hex_encode(d, 32, hex);
                    sb_printf(&v->flags, "%s=%s%s\n", name, hex, eq ? eq : "");
                }
                free(file);
                break;
            }
            case K_NOCACHE:
                not_cacheable(v, "incremental snapshot/debug option", ST_BYPASS_ARGS);
                break;
            }
        }
        if (!matched) not_cacheable(v, "unrecognised option", ST_BYPASS_ARGS);
    }
    if (!v->has_out) return V_PASS;
    if (!v->src) not_cacheable(v, "no input file", ST_BYPASS_ARGS);
    if (!v->setup) not_cacheable(v, "no --setup file (Lake older than ~v4.22)", ST_BYPASS_NOSETUP);
    return v->why ? V_BYPASS : V_CACHE;
}

/* --------------------------------------------------------------------------------- the key */

static bool key_trace; /* LEANCC_DEBUG_KEY=1: print every key field to stderr */

static void kput_trace(char tag, const void *d, size_t n)
{
    {
        strbuf sb;
        sb_init(&sb);
        sb_printf(&sb, "leancc: key %c %zu ", tag, n);
        if ((tag == 'f' || tag == 'S') && n == 32) {
            char hex[65];
            hex_encode(d, 32, hex);
            sb_puts(&sb, hex);
        } else {
            for (size_t i = 0; i < n; i++) {
                unsigned char ch = ((const unsigned char *)d)[i];
                if (ch >= 0x20 && ch < 0x7f) sb_putc(&sb, (char)ch);
                else sb_printf(&sb, "\\x%02x", ch);
            }
        }
        sb_putc(&sb, '\n');
        write_all(STDERR_FILENO, sb.buf, sb.len);
        sb_free(&sb);
    }
}

static void kput(sha256_ctx *k, char tag, const void *d, size_t n)
{
    if (key_trace) kput_trace(tag, d, n);
    uint8_t hdr[9];
    hdr[0] = (uint8_t)tag;
    for (int b = 0; b < 8; b++) hdr[1 + b] = (uint8_t)((uint64_t)n >> (8 * b));
    sha256_update(k, hdr, sizeof hdr);
    sha256_update(k, d, n);
}

static int hexval(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void put_utf8(strbuf *sb, uint32_t cp)
{
    char b[4];
    if (cp < 0x80) {
        sb_putc(sb, (char)cp);
    } else if (cp < 0x800) {
        b[0] = (char)(0xC0 | (cp >> 6));
        b[1] = (char)(0x80 | (cp & 0x3F));
        sb_putn(sb, b, 2);
    } else if (cp < 0x10000) {
        b[0] = (char)(0xE0 | (cp >> 12));
        b[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (char)(0x80 | (cp & 0x3F));
        sb_putn(sb, b, 3);
    } else {
        b[0] = (char)(0xF0 | (cp >> 18));
        b[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        b[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[3] = (char)(0x80 | (cp & 0x3F));
        sb_putn(sb, b, 4);
    }
}

/* Decode the JSON string starting at js[*i] == '"'. Returns 0 and advances *i past the closing
 * quote, or -1 on malformed input. Runs without escapes are copied in one go. */
static int json_string(const char *js, size_t n, size_t *i, strbuf *out)
{
    size_t j = *i + 1;
    out->len = 0;
    for (;;) {
        size_t k = j;
        while (k < n && js[k] != '"' && js[k] != '\\') k++;
        if (k > j) sb_putn(out, js + j, k - j);
        if (k >= n) return -1;
        if (js[k] == '"') {
            *i = k + 1;
            return 0;
        }
        j = k + 1; /* backslash escape */
        if (j >= n) return -1;
        char c = js[j++];
        switch (c) {
        case '"': case '\\': case '/': sb_putc(out, c); break;
        case 'b': sb_putc(out, '\b'); break;
        case 'f': sb_putc(out, '\f'); break;
        case 'n': sb_putc(out, '\n'); break;
        case 'r': sb_putc(out, '\r'); break;
        case 't': sb_putc(out, '\t'); break;
        case 'u': {
            uint32_t cp = 0;
            for (int q = 0; q < 4; q++) {
                int h = j < n ? hexval(js[j++]) : -1;
                if (h < 0) return -1;
                cp = cp << 4 | (uint32_t)h;
            }
            if (cp >= 0xD800 && cp < 0xDC00 && j + 6 <= n && js[j] == '\\' && js[j + 1] == 'u') {
                uint32_t lo = 0;
                for (int q = 0; q < 4; q++) {
                    int h = hexval(js[j + 2 + (size_t)q]);
                    if (h < 0) return -1;
                    lo = lo << 4 | (uint32_t)h;
                }
                if (lo >= 0xDC00 && lo < 0xE000) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    j += 6;
                }
            }
            put_utf8(out, cp);
            break;
        }
        default: return -1;
        }
    }
}

/* Hash the setup JSON with every string that names an existing file replaced by the file's
 * content digest. Insignificant whitespace is dropped: Lake pretty-prints the file and wraps lines
 * by width, so the layout depends on the length of the (location-specific) paths in it.
 * Three passes: tokenise, digest every referenced file in one parallel batch (a Mathlib-based
 * module lists tens of thousands of imported artifacts), then feed the key in order.
 * Also extracts the top-level "name" (the module name) for logs. */
struct jtok {
    char kind;       /* 'j' structure, 's' string */
    const char *ptr; /* NUL-terminated for strings */
    size_t len;
    long job;        /* index into the digest jobs, or -1 */
};

/* `js` is modified in place: the closing quote of every string without escapes becomes a NUL,
 * so that its bytes can be used as a path without copying (a Mathlib setup file is ~7 MB). */
static int hash_setup(sha256_ctx *k, char *js, size_t n, char **module)
{
    strbuf arena, s;
    sb_init(&arena);
    sb_init(&s);
    struct jtok *toks = NULL;
    size_t ntok = 0, captok = 0, njobs = 0;
    size_t i = 0;
    int depth = 0, rc = 0;
    bool prev_is_key = false;
    const char *prev = "";
    size_t prev_len = 0;
    /* Escaped strings and whitespace-stripped structure are copied into `arena`; tokens refer to
     * it by offset until it stops growing. */
    struct { size_t tok, off; } *fix = NULL;
    size_t nfix = 0, capfix = 0;
#define PUSH_TOK(K, P, L, J)                                                                       \
    do {                                                                                           \
        if (ntok == captok) toks = xrealloc(toks, (captok = captok ? 2 * captok : 4096) * sizeof *toks); \
        toks[ntok++] = (struct jtok){(K), (P), (L), (J)};                                          \
    } while (0)
#define PUSH_ARENA_TOK(K, OFF, L, J)                                                               \
    do {                                                                                           \
        if (nfix == capfix) fix = xrealloc(fix, (capfix = capfix ? 2 * capfix : 256) * sizeof *fix); \
        fix[nfix].tok = ntok;                                                                      \
        fix[nfix++].off = (OFF);                                                                   \
        PUSH_TOK((K), NULL, (L), (J));                                                             \
    } while (0)
    while (i < n) {
        if (js[i] != '"') {
            /* structural text up to the next string: track nesting, drop whitespace */
            size_t q = i;
            bool ws = false;
            while (q < n && js[q] != '"') {
                char c = js[q];
                if (c == '{' || c == '[') depth++;
                else if (c == '}' || c == ']') depth--;
                else if (c == ':' && depth == 1) prev_is_key = true;
                else if (c == ',') prev_is_key = false;
                else if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ws = true;
                q++;
            }
            if (!ws) {
                PUSH_TOK('j', js + i, q - i, -1L);
            } else {
                size_t off = arena.len;
                for (size_t p = i; p < q; p++)
                    if (js[p] != ' ' && js[p] != '\t' && js[p] != '\n' && js[p] != '\r') sb_putc(&arena, js[p]);
                if (arena.len > off) PUSH_ARENA_TOK('j', off, arena.len - off, -1L);
            }
            i = q;
            continue;
        }
        size_t a = i + 1, b = n;
        const char *quote = memchr(js + a, '"', n - a);
        if (quote) {
            b = (size_t)(quote - js);
            const char *bs = memchr(js + a, '\\', b - a);
            if (bs) b = (size_t)(bs - js); /* escaped string: decoded below */
        }
        const char *str;
        size_t len;
        bool in_arena = false;
        size_t aoff = 0;
        if (b < n && js[b] == '"') {
            js[b] = 0; /* terminate in place */
            str = js + a;
            len = b - a;
            i = b + 1;
        } else {
            if (json_string(js, n, &i, &s) < 0) {
                rc = -1;
                break;
            }
            aoff = arena.len;
            sb_putn(&arena, s.buf, s.len);
            sb_putc(&arena, 0);
            in_arena = true;
            str = s.buf;
            len = s.len;
        }
        bool candidate = len > 1 && str[0] == '/' && strlen(str) == len;
        long job = candidate ? (long)njobs++ : -1L;
        if (in_arena) PUSH_ARENA_TOK('s', aoff, len, job);
        else PUSH_TOK('s', str, len, job);
        if (prev_is_key && depth == 1 && prev_len == 4 && !memcmp(prev, "name", 4) && !*module)
            *module = xstrndup(str, len);
        prev_is_key = false;
        if (in_arena) {
            prev = "";
            prev_len = 0;
        } else {
            prev = str;
            prev_len = len;
        }
    }
#undef PUSH_TOK
#undef PUSH_ARENA_TOK
    for (size_t f = 0; f < nfix; f++) toks[fix[f].tok].ptr = arena.buf + fix[f].off;
    free(fix);
    struct digest_job *jobs = NULL;
    if (rc == 0 && njobs) {
        jobs = xmalloc(njobs * sizeof *jobs);
        for (size_t t = 0; t < ntok; t++)
            if (toks[t].job >= 0) {
                jobs[toks[t].job].path = toks[t].ptr;
                jobs[toks[t].job].state = 0;
            }
        digest_files(jobs, njobs);
    }
    /* Feed the key through a fixed buffer: byte-for-byte what kput() would produce field by
     * field, without 100k+ small hash updates. */
    static uint8_t ks[1 << 16];
    size_t kl = 0;
    for (size_t t = 0; rc == 0 && t < ntok; t++) {
        const struct jtok *tk = &toks[t];
        bool file = tk->job >= 0 && jobs[tk->job].state == 1;
        const uint8_t *d = file ? jobs[tk->job].digest : (const uint8_t *)tk->ptr;
        size_t len = file ? 32 : tk->len;
        if (key_trace) kput_trace(file ? 'f' : tk->kind, d, len);
        if (kl + 9 + len > sizeof ks) {
            sha256_update(k, ks, kl);
            kl = 0;
        }
        ks[kl] = (uint8_t)(file ? 'f' : tk->kind);
        for (int bb = 0; bb < 8; bb++) ks[kl + 1 + (size_t)bb] = (uint8_t)((uint64_t)len >> (8 * bb));
        kl += 9;
        if (len > sizeof ks - kl) {
            sha256_update(k, ks, kl);
            sha256_update(k, d, len);
            kl = 0;
        } else {
            memcpy(ks + kl, d, len);
            kl += len;
        }
    }
    if (kl) sha256_update(k, ks, kl);
    free(jobs);
    free(toks);
    sb_free(&arena);
    sb_free(&s);
    return rc;
}

static bool tokenizable_path(const char *s)
{
    if (s[0] != '/') return false; /* short relative names could collide with message text */
    for (const unsigned char *p = (const unsigned char *)s; *p; p++)
        if (*p < 0x20 || *p == '"' || *p == '\\' || *p >= 0x7f) return false;
    return true;
}

static void put_env(sha256_ctx *k, const char *name, const char *cwd)
{
    const char *val = getenv(name);
    strbuf sb;
    sb_init(&sb);
    sb_printf(&sb, "%s=", name);
    if (!val) {
        sb_puts(&sb, "<unset>");
    } else if (!strcmp(name, "LEAN_PATH")) {
        char *copy = xstrdup(val), *save = NULL;
        bool first = true;
        for (char *e = strtok_r(copy, ":", &save); e; e = strtok_r(NULL, ":", &save)) {
            if (!first) sb_putc(&sb, ':');
            first = false;
            put_location_free(&sb, e, cwd);
        }
        free(copy);
    } else {
        sb_puts(&sb, val);
    }
    kput(k, 'E', sb.buf, sb.len);
    sb_free(&sb);
}

/* ----------------------------------------------------------------------------- entry files */

struct produced {
    int tag;
    char *name;
    uint64_t size;
    uint8_t digest[32];
    bool have_digest;
};

struct manifest {
    char *module;
    int64_t compile_ms;
    bool tokenized;
    bool redirect; /* location-specific: the entry lives under the location key */
    unsigned locmask; /* which location strings that key covers (bit i: ctx.loc[i]) */
    struct produced *files;
    size_t nfiles;
    uint64_t out_size, err_size;
};

static void manifest_free(struct manifest *m)
{
    for (size_t i = 0; i < m->nfiles; i++) free(m->files[i].name);
    free(m->files);
    free(m->module);
    memset(m, 0, sizeof *m);
}

static int tag_index(char t)
{
    for (int i = 0; i < NOUT; i++)
        if (OUT_TAG[i] == t) return i;
    return -1;
}

static bool parse_digest(const char *hex, uint8_t d[32])
{
    if (strlen(hex) < 64) return false;
    for (int i = 0; i < 32; i++) {
        int hi = hexval(hex[2 * i]), lo = hexval(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return false;
        d[i] = (uint8_t)(hi << 4 | lo);
    }
    return true;
}

static int manifest_parse(char *text, struct manifest *m)
{
    memset(m, 0, sizeof *m);
    size_t cap = 0;
    bool header = false, end = false;
    char *save = NULL;
    for (char *line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        if (!header) {
            if (strcmp(line, "leancc-entry 1")) return -1;
            header = true;
        } else if (!strncmp(line, "module ", 7)) {
            free(m->module);
            m->module = xstrdup(line + 7);
        } else if (!strncmp(line, "compile_ms ", 11)) {
            m->compile_ms = strtoll(line + 11, NULL, 10);
        } else if (!strncmp(line, "tokenized ", 10)) {
            m->tokenized = line[10] == '1';
        } else if (!strncmp(line, "location-specific ", 18)) {
            m->redirect = true;
            m->locmask = (unsigned)strtoul(line + 18, NULL, 10);
        } else if (!strncmp(line, "stdout ", 7)) {
            m->out_size = strtoull(line + 7, NULL, 10);
        } else if (!strncmp(line, "stderr ", 7)) {
            m->err_size = strtoull(line + 7, NULL, 10);
        } else if (!strncmp(line, "file ", 5)) {
            /* file <tag> <size> <sha256> <name> */
            char *p = line + 5, *e;
            int tag = tag_index(*p);
            if (tag < 0 || p[1] != ' ') return -1;
            p += 2;
            unsigned long long size = strtoull(p, &e, 10);
            if (e == p || *e != ' ') return -1;
            p = e + 1;
            struct produced f = {.tag = tag, .size = size};
            if (!parse_digest(p, f.digest) || p[64] != ' ' || !p[65]) return -1;
            f.have_digest = true;
            f.name = xstrdup(p + 65);
            if (strchr(f.name, '/') || !strcmp(f.name, ".") || !strcmp(f.name, "..")) {
                free(f.name);
                return -1;
            }
            if (m->nfiles == cap) m->files = xrealloc(m->files, (cap = cap ? 2 * cap : 8) * sizeof *m->files);
            m->files[m->nfiles++] = f;
        } else if (!strcmp(line, "end")) {
            end = true;
        }
    }
    return header && end ? 0 : -1;
}

static char *dest_path(const struct inv *v, int tag, const char *name)
{
    char *dir = path_dirname(v->out[tag].path);
    char *p = path_join(dir, name);
    free(dir);
    return p;
}

/* Write `data` to fd, replacing SRC_TOKEN by the current source path when `src` is given. */
static int emit(int fd, const char *data, size_t n, const char *src)
{
    if (!src) return write_all(fd, data, n);
    strbuf sb;
    sb_init(&sb);
    const char *p = data, *end = data + n;
    size_t tl = sizeof SRC_TOKEN - 1;
    while (p < end) {
        const char *q = memmem(p, (size_t)(end - p), SRC_TOKEN, tl);
        if (!q) {
            sb_putn(&sb, p, (size_t)(end - p));
            break;
        }
        sb_putn(&sb, p, (size_t)(q - p));
        sb_puts(&sb, src);
        p = q + tl;
    }
    int rc = write_all(fd, sb.buf, sb.len);
    sb_free(&sb);
    return rc;
}

static char *tokenize(const char *data, size_t n, const char *src, size_t *outlen)
{
    strbuf sb;
    sb_init(&sb);
    size_t sl = strlen(src);
    const char *p = data, *end = data + n;
    while (p < end) {
        const char *q = memmem(p, (size_t)(end - p), src, sl);
        if (!q) {
            sb_putn(&sb, p, (size_t)(end - p));
            break;
        }
        sb_putn(&sb, p, (size_t)(q - p));
        sb_puts(&sb, SRC_TOKEN);
        p = q + sl;
    }
    *outlen = sb.len;
    return sb.buf;
}

static void retire_entry(const char *entry)
{
    char *grave = data_path("tmp/corrupt.%ld.%lld", (long)getpid(), (long long)mono_ns());
    if (rename(entry, grave) == 0) rm_rf(grave);
    free(grave);
}

enum hit_result { HIT_NONE, HIT_SERVED, HIT_REDIRECT, HIT_CORRUPT, HIT_IOERROR };

/* Serve a hit from `entry`: validate everything first, then deliver outputs atomically, then
 * replay stdout/stderr. A location-specific marker yields HIT_REDIRECT when `allow_redirect`. */
static enum hit_result try_hit(const struct inv *v, const char *entry, bool allow_redirect, struct manifest *m)
{
    memset(m, 0, sizeof *m);
    char *mpath = path_join(entry, "manifest");
    char *text = read_file(mpath, NULL);
    if (!text) {
        free(mpath);
        return HIT_NONE;
    }
    enum hit_result res = HIT_CORRUPT;
    char *out = NULL, *err = NULL, **srcs = NULL;
    size_t outlen = 0, errlen = 0;
    if (manifest_parse(text, m) < 0) goto done;
    if (m->redirect) {
        if (allow_redirect) {
            set_mtime_now(mpath);
            res = HIT_REDIRECT;
        }
        goto done;
    }
    /* every requested primary output must be present */
    for (int t = 0; t < NOUT; t++) {
        if (!v->out[t].path) continue;
        bool found = false;
        for (size_t f = 0; f < m->nfiles && !found; f++)
            found = m->files[f].tag == t && !strcmp(m->files[f].name, path_basename(v->out[t].path));
        if (!found) goto done;
    }
    srcs = xcalloc(m->nfiles + 1, sizeof(char *));
    for (size_t f = 0; f < m->nfiles; f++) {
        const struct produced *p = &m->files[f];
        if (!v->out[p->tag].path) goto done;
        srcs[f] = xasprintf("%s/%c/%s", entry, OUT_TAG[p->tag], p->name);
        struct stat st;
        if (stat(srcs[f], &st) < 0 || (uint64_t)st.st_size != p->size) goto done;
        if (cfg.verify) {
            uint8_t d[32];
            int fd = open(srcs[f], O_RDONLY | O_CLOEXEC);
            int ok = fd >= 0 && sha256_fd(fd, d) == 0 && !memcmp(d, p->digest, 32);
            if (fd >= 0) close(fd);
            if (!ok) goto done;
        }
    }
    char *op = path_join(entry, "stdout"), *ep = path_join(entry, "stderr");
    out = read_file(op, &outlen);
    err = read_file(ep, &errlen);
    free(op);
    free(ep);
    if (!out || !err || outlen != m->out_size || errlen != m->err_size) goto done;

    res = HIT_IOERROR;
    for (size_t f = 0; f < m->nfiles; f++) {
        char *dst = dest_path(v, m->files[f].tag, m->files[f].name);
        struct stat st;
        int rc = copy_file_atomic(srcs[f], dst, &st);
        if (rc == 0) digest_memo_record(&st, m->files[f].digest);
        else warnmsg("cannot write %s: %s", dst, strerror(errno));
        free(dst);
        if (rc) goto done;
    }
    const char *src = m->tokenized ? v->src : NULL;
    emit(STDOUT_FILENO, out, outlen, src);
    emit(STDERR_FILENO, err, errlen, src);
    set_mtime_now(mpath); /* LRU clock for gc */
    res = HIT_SERVED;
done:
    if (res == HIT_CORRUPT) {
        log_event("discarding unusable entry %s", entry);
        retire_entry(entry);
    }
    if (srcs)
        for (size_t f = 0; f < m->nfiles; f++) free(srcs[f]);
    free(srcs);
    free(out);
    free(err);
    free(text);
    free(mpath);
    return res;
}

/* ---------------------------------------------------------------------------- compilation */

static volatile sig_atomic_t g_child, g_signal;

static void forward_signal(int sig)
{
    g_signal = sig;
    if (g_child > 0) kill((pid_t)g_child, sig);
}

static const int FORWARDED[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};

static int run_compiler(const char *lean, char **argv, const char *out_path, const char *err_path)
{
    struct sigaction sa, old[4];
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = forward_signal;
    sigemptyset(&sa.sa_mask);
    for (int s = 0; s < 4; s++) sigaction(FORWARDED[s], &sa, &old[s]);
    pid_t pid = fork();
    if (pid == 0) {
        for (int s = 0; s < 4; s++) sigaction(FORWARDED[s], &old[s], NULL);
        int fo = open(out_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
        int fe = open(err_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
        if (fo < 0 || fe < 0 || dup2(fo, STDOUT_FILENO) < 0 || dup2(fe, STDERR_FILENO) < 0) _exit(127);
        execv(lean, argv);
        _exit(127);
    }
    int status = 127 << 8;
    if (pid > 0) {
        g_child = pid;
        while (waitpid(pid, &status, 0) < 0) {
            if (errno != EINTR) {
                status = 127 << 8;
                break;
            }
        }
        g_child = 0;
    }
    for (int s = 0; s < 4; s++) sigaction(FORWARDED[s], &old[s], NULL);
    if (pid < 0) return -1;
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 127;
}

/* SHA-256 of a file, noting which of `needles` occur in it (bit i of *found for needles[i]). */
static int hash_and_scan(const char *path, const char *const *needles, int nneedles, uint8_t d[32],
                         uint64_t *size, unsigned *found)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    size_t keep = 0;
    for (int i = 0; i < nneedles; i++)
        if (needles[i] && strlen(needles[i]) > keep + 1) keep = strlen(needles[i]) - 1;
    size_t chunk = (size_t)1 << 20;
    char *buf = xmalloc(chunk + keep);
    size_t have = 0;
    sha256_ctx c;
    sha256_init(&c);
    *size = 0;
    *found = 0;
    int rc = 0;
    for (;;) {
        ssize_t r = read(fd, buf + have, chunk);
        if (r < 0) {
            if (errno == EINTR) continue;
            rc = -1;
            break;
        }
        if (r == 0) break;
        sha256_update(&c, buf + have, (size_t)r);
        *size += (uint64_t)r;
        size_t total = have + (size_t)r;
        for (int i = 0; i < nneedles; i++)
            if (needles[i] && *needles[i] && !(*found & (1u << i)) && memmem(buf, total, needles[i], strlen(needles[i])))
                *found |= 1u << i;
        have = total < keep ? total : keep;
        memmove(buf, buf + total - have, have);
    }
    close(fd);
    free(buf);
    if (rc == 0) sha256_final(&c, d);
    return rc;
}

static void list_produced(const char *stage, const struct inv *v, struct produced **files, size_t *n)
{
    size_t cap = 8;
    *files = xcalloc(cap, sizeof **files);
    *n = 0;
    for (int t = 0; t < NOUT; t++) {
        if (!v->out[t].path) continue;
        char *dir = xasprintf("%s/%c", stage, OUT_TAG[t]);
        DIR *d = opendir(dir);
        if (d) {
            struct dirent *e;
            while ((e = readdir(d)) != NULL) {
                if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
                char *p = path_join(dir, e->d_name);
                if (is_regular_file(p)) {
                    if (*n == cap) *files = xrealloc(*files, (cap = cap ? 2 * cap : 8) * sizeof **files);
                    (*files)[(*n)++] = (struct produced){.tag = t, .name = xstrdup(e->d_name)};
                }
                free(p);
            }
            closedir(d);
        }
        free(dir);
    }
}

static _Noreturn void exec_real(const char *lean, int argc, char **argv)
{
    char **nargv = xcalloc((size_t)argc + 2, sizeof(char *));
    nargv[0] = (char *)lean;
    for (int i = 0; i < argc; i++) nargv[i + 1] = argv[i];
    execv(lean, nargv);
    warnmsg("cannot execute %s: %s", lean, strerror(errno));
    _exit(127);
}

#define NLOC 4 /* source path, working directory, overlay sysroot, toolchain prefix */

struct ctx {
    struct inv *v;
    const char *lean;     /* toolchain binary used for compiling */
    const char *loc[NLOC]; /* location strings that must not leak into shared entries */
    char key0[65];        /* location-independent key */
    char key1[65];        /* location-specific key (used when outputs embed a location) */
    char *entry0, *entry1;
    unsigned marker_mask; /* location mask recorded at key0, if a marker exists */
    const char *key;      /* the key of the entry actually used (for logs) */
    char *module;
    int lock_fd;
    char *lock_path;
    int64_t t0;
    int64_t delta[ST_COUNT];
};

static void unlock(struct ctx *c, bool remove)
{
    if (c->lock_fd < 0) return;
    if (remove) unlink(c->lock_path);
    close(c->lock_fd);
    c->lock_fd = -1;
}

static void finish_hit(struct ctx *c, const struct manifest *m, bool coalesced)
{
    int64_t us = (mono_ns() - c->t0) / 1000;
    c->delta[coalesced ? ST_HIT_COALESCED : ST_HIT]++;
    c->delta[ST_SAVED_MS] += m->compile_ms;
    c->delta[ST_HIT_US] += us;
    log_event("hit%s %.16s %s %.2f ms (saved %lld ms)", coalesced ? " (coalesced)" : "", c->key,
              c->module ? c->module : "?", (double)us / 1000.0, (long long)m->compile_ms);
    stats_add(c->delta);
}

/* Location-specific key: K0 plus the location strings selected by `mask` -- only those that were
 * actually found in the artifacts, so e.g. the overlay path does not split entries needlessly. */
static void set_location_key(struct ctx *c, unsigned mask)
{
    sha256_ctx lk;
    uint8_t d[32];
    sha256_init(&lk);
    kput(&lk, 'V', "leancc-location-" LEANCC_FORMAT, strlen("leancc-location-" LEANCC_FORMAT));
    kput(&lk, 'K', c->key0, 64);
    for (int l = 0; l < NLOC; l++) {
        const char *s = (mask & (1u << l)) && c->loc[l] ? c->loc[l] : "";
        kput(&lk, 'L', s, strlen(s));
    }
    sha256_final(&lk, d);
    hex_encode(d, 32, c->key1);
    free(c->entry1);
    c->entry1 = data_path("objects/%.2s/%s", c->key1, c->key1);
}

/* Look up the location-independent entry, following a location-specific marker. */
static enum hit_result lookup(struct ctx *c, struct manifest *m)
{
    c->key = c->key0;
    enum hit_result r = try_hit(c->v, c->entry0, true, m);
    if (r != HIT_REDIRECT) return r;
    c->marker_mask = m->locmask;
    set_location_key(c, m->locmask);
    manifest_free(m);
    c->key = c->key1;
    return try_hit(c->v, c->entry1, false, m);
}

/* Publish `stage` as the entry at `entry`. Returns true if this process published it. */
static bool publish(const char *stage, const char *entry)
{
    char *parent = path_dirname(entry);
    bool ok = false;
    if (mkdir_p(parent) == 0) {
        for (int attempt = 0; attempt < 2 && !ok; attempt++) {
            if (rename(stage, entry) == 0) ok = true;
            else if ((errno == EEXIST || errno == ENOTEMPTY) && cfg.recache && attempt == 0) retire_entry(entry);
            else break; /* a concurrent writer published the same key first: keep theirs */
        }
    }
    free(parent);
    return ok;
}

/* Record at K0 that the artifacts of this key embed the locations in `mask`. */
static void publish_marker(struct ctx *c, unsigned mask)
{
    if (c->marker_mask == mask) return;
    static unsigned seq;
    char *text = xasprintf("leancc-entry 1\nkey %s\nmodule %s\nlocation-specific %u\nend\n", c->key0,
                           c->module ? c->module : "", mask);
    char *existing = path_join(c->entry0, "manifest");
    if (c->marker_mask) {
        write_file_atomic(existing, text, strlen(text)); /* widen an existing marker */
    } else {
        char *mstage = data_path("tmp/%s.%ld.m%u", c->key0, (long)getpid(), seq++);
        char *mpath = path_join(mstage, "manifest");
        if (mkdir_p(mstage) == 0 && write_file_atomic(mpath, text, strlen(text)) == 0 && !publish(mstage, c->entry0))
            rm_rf(mstage);
        free(mpath);
        free(mstage);
    }
    free(existing);
    free(text);
}

static int compile_and_store(struct ctx *c)
{
    struct inv *v = c->v;
    static unsigned seq;
    char *stage = data_path("tmp/%s.%ld.%u", c->key0, (long)getpid(), seq++);
    bool staged = mkdir_p(stage) == 0;
    for (int t = 0; t < NOUT && staged; t++) {
        if (!v->out[t].path) continue;
        char *d = xasprintf("%s/%c", stage, OUT_TAG[t]);
        staged = mkdir(d, 0777) == 0;
        free(d);
    }
    if (!staged) {
        warnmsg("cannot create staging directory %s: %s (compiling without the cache)", stage, strerror(errno));
        rm_rf(stage);
        unlock(c, false);
        c->delta[ST_INTERNAL_ERROR]++;
        stats_add(c->delta);
        exec_real(c->lean, v->argc, v->argv);
    }

    /* argv with every output redirected into the staging directory */
    char **nargv = xcalloc((size_t)v->argc + 2, sizeof(char *));
    nargv[0] = (char *)c->lean;
    for (int i = 0; i < v->argc; i++) nargv[i + 1] = v->argv[i];
    for (int t = 0; t < NOUT; t++) {
        const struct output *o = &v->out[t];
        if (!o->path) continue;
        nargv[o->argi + 1] = xasprintf("%.*s%s/%c/%s", (int)o->prefix_len, v->argv[o->argi], stage, OUT_TAG[t],
                                       path_basename(o->path));
    }
    if (v->rel_src) nargv[v->src_i + 1] = (char *)v->rel_src;
    char *so = path_join(stage, "stdout"), *se = path_join(stage, "stderr");
    int64_t tc = mono_ns();
    int code = run_compiler(c->lean, nargv, so, se);
    int64_t compile_ms = (mono_ns() - tc) / 1000000;
    if (g_signal) {
        int sig = g_signal;
        rm_rf(stage);
        unlock(c, false);
        signal(sig, SIG_DFL);
        raise(sig);
        _exit(128 + sig);
    }
    size_t outlen = 0, errlen = 0;
    char *out = read_file(so, &outlen), *err = read_file(se, &errlen);
    if (!out) out = xstrdup(""), outlen = 0;
    if (!err) err = xstrdup(""), errlen = 0;

    struct produced *files;
    size_t nfiles;
    list_produced(stage, v, &files, &nfiles);
    bool primary = true;
    for (int t = 0; t < NOUT; t++) {
        if (!v->out[t].path) continue;
        char *p = xasprintf("%s/%c/%s", stage, OUT_TAG[t], path_basename(v->out[t].path));
        primary = primary && is_regular_file(p);
        free(p);
    }

    /* Hash every artifact and look for paths in it: the staging directory must never appear
     * (staging would not be transparent); any location string makes the entry location-specific. */
    bool store = code == 0 && primary && !cfg.readonly;
    const char *unstored = cfg.readonly ? "read-only mode" : NULL;
    unsigned locmask = 0; /* bit l: c->loc[l] occurs in an artifact or in the messages */
    const char *needles[1 + NLOC] = {stage, c->loc[0], c->loc[1], c->loc[2], c->loc[3]};
    uint64_t entry_bytes = 0;
    for (size_t f = 0; f < nfiles; f++) {
        unsigned found = 0;
        const char *name = files[f].name ? files[f].name : "";
        char *p = xasprintf("%s/%c/%s", stage, OUT_TAG[files[f].tag], name);
        if (hash_and_scan(p, needles, 1 + NLOC, files[f].digest, &files[f].size, &found) == 0) {
            files[f].have_digest = true;
        } else {
            store = false;
            unstored = "cannot read compiler output";
        }
        free(p);
        if (found & 1u) {
            warnmsg("%s embeds its output path; compiling without the cache", files[f].name);
            rm_rf(stage);
            unlock(c, false);
            c->delta[ST_BYPASS]++;
            stats_add(c->delta);
            exec_real(c->lean, v->argc, v->argv);
        }
        locmask |= found >> 1;
        if (strchr(files[f].name, '\n')) {
            store = false;
            unstored = "unusual output file name";
        }
        entry_bytes += (files[f].size + 4095) / 4096 * 4096;
    }

    /* Messages: the absolute source path is replaced by a placeholder (re-expanded on replay);
     * any other location string makes the entry location-specific. */
    bool tokenized = store && !v->rel_src && tokenizable_path(v->src);
    char *tout = NULL, *terr = NULL;
    size_t toutlen = outlen, terrlen = errlen;
    if (tokenized) {
        if (memmem(out, outlen, SRC_TOKEN, sizeof SRC_TOKEN - 1) || memmem(err, errlen, SRC_TOKEN, sizeof SRC_TOKEN - 1)) {
            store = false;
            unstored = "compiler output contains the path placeholder";
        } else {
            tout = tokenize(out, outlen, v->src, &toutlen);
            terr = tokenize(err, errlen, v->src, &terrlen);
        }
    }
    for (int l = 1; l < NLOC && store; l++) {
        const char *needle = c->loc[l];
        if (!needle || !*needle) continue;
        size_t nl = strlen(needle);
        if (memmem(tout ? tout : out, toutlen, needle, nl) || memmem(terr ? terr : err, terrlen, needle, nl))
            locmask |= 1u << l;
    }
    bool located = locmask != 0;
    if (located) {
        locmask |= c->marker_mask;
        set_location_key(c, locmask);
        free(tout);
        free(terr);
        tout = terr = NULL;
        toutlen = outlen;
        terrlen = errlen;
        tokenized = false;
    }

    bool published = false;
    const char *entry = located ? c->entry1 : c->entry0;
    c->key = located ? c->key1 : c->key0;
    if (store) {
        strbuf man;
        sb_init(&man);
        sb_printf(&man, "leancc-entry 1\nkey %s\nmodule %s\ncompile_ms %lld\ntokenized %d\n", c->key,
                  c->module ? c->module : "", (long long)compile_ms, tokenized ? 1 : 0);
        for (size_t f = 0; f < nfiles; f++) {
            char hex[65];
            hex_encode(files[f].digest, 32, hex);
            sb_printf(&man, "file %c %llu %s %s\n", OUT_TAG[files[f].tag], (unsigned long long)files[f].size, hex,
                      files[f].name);
        }
        sb_printf(&man, "stdout %zu\nstderr %zu\nend\n", toutlen, terrlen);
        char *mp = path_join(stage, "manifest");
        bool ok = write_file_atomic(so, tout ? tout : out, toutlen) == 0 &&
                  write_file_atomic(se, terr ? terr : err, terrlen) == 0 &&
                  write_file_atomic(mp, man.buf, man.len) == 0;
        entry_bytes += (toutlen + terrlen + man.len + 3 * 4095) / 4096 * 4096;
        free(mp);
        sb_free(&man);
        if (ok && located) publish_marker(c, locmask);
        if (ok) published = publish(stage, entry);
        else unstored = "cannot write cache entry";
    }
    free(tout);
    free(terr);
    unlock(c, published);

    /* deliver: from the published entry, or from the staging directory */
    const char *root = published ? entry : stage;
    for (size_t f = 0; f < nfiles; f++) {
        char *src = xasprintf("%s/%c/%s", root, OUT_TAG[files[f].tag], files[f].name);
        char *dst = dest_path(v, files[f].tag, files[f].name);
        struct stat st;
        if (copy_file_atomic(src, dst, &st) == 0) {
            if (files[f].have_digest) digest_memo_record(&st, files[f].digest);
        } else {
            warnmsg("cannot write %s: %s", dst, strerror(errno));
            if (code == 0) code = 1;
        }
        free(src);
        free(dst);
    }
    write_all(STDOUT_FILENO, out, outlen);
    write_all(STDERR_FILENO, err, errlen);
    if (!published) rm_rf(stage);

    const char *mod = c->module ? c->module : "?";
    if (code != 0) {
        c->delta[ST_COMPILE_ERROR]++;
        log_event("compile failed (exit %d) %.16s %s", code, c->key, mod);
    } else if (published) {
        c->delta[ST_MISS]++;
        if (located) c->delta[ST_MISS_LOCATED]++;
        c->delta[ST_STORED_BYTES] += (int64_t)entry_bytes;
        log_event("miss %.16s %s compiled in %lld ms, stored%s", c->key, mod, (long long)compile_ms,
                  located ? " (location-specific: artifacts embed the source path)" : "");
    } else {
        c->delta[ST_MISS_UNSTORED]++;
        log_event("miss %.16s %s compiled in %lld ms, not stored (%s)", c->key, mod, (long long)compile_ms,
                  unstored ? unstored : "concurrent writer");
    }
    c->delta[ST_COMPILE_MS] += compile_ms;
    stats_add(c->delta);
    if (published) maybe_spawn_gc();

    for (size_t f = 0; f < nfiles; f++) free(files[f].name);
    free(files);
    free(out);
    free(err);
    free(so);
    free(se);
    free(stage);
    return code;
}

/* ------------------------------------------------------------------------------- main path */

static bool has_io_marker(const char *text, size_t n)
{
    for (const char *const *m = IO_MARKERS; *m; m++)
        if (memmem(text, n, *m, strlen(*m))) return true;
    return false;
}

int wrap_main(const char *argv0, int argc, char **argv)
{
    int64_t t0 = mono_ns();
    char *real = NULL, *overlay = NULL;
    if (resolve_real_lean(argv0, &real, &overlay) < 0) return 127;
    if (cfg.disabled) exec_real(real, argc, argv);

    char *cwd = cwd_path();
    struct inv v = {.argc = argc, .argv = argv};
    sb_init(&v.flags);
    enum verdict vd = parse(&v, cwd);
    if (vd == V_PASS) exec_real(real, argc, argv);

    struct ctx c = {.v = &v, .lock_fd = -1, .t0 = t0};
    size_t srclen = 0;
    char *srcbuf = NULL;
    if (vd == V_CACHE) {
        srcbuf = read_file(v.src, &srclen);
        if (!srcbuf) not_cacheable(&v, "unreadable source", ST_BYPASS);
        else if (!cfg.unsafe_io && has_io_marker(srcbuf, srclen))
            not_cacheable(&v, "source uses #eval/run_cmd/include_str (set LEANCC_CACHE_UNSAFE_IO=1)", ST_BYPASS_IO);
        for (int t = 0; t < NOUT && !v.why; t++) {
            if (!v.out[t].path) continue;
            char *dir = path_dirname(v.out[t].path);
            struct stat st;
            if (stat(dir, &st) < 0 || !S_ISDIR(st.st_mode)) not_cacheable(&v, "output directory missing", ST_BYPASS);
            free(dir);
        }
    }
    if (v.why) {
        c.delta[ST_BYPASS]++;
        if (v.why_kind != ST_BYPASS) c.delta[v.why_kind]++;
        log_event("bypass %s: %s", v.src ? v.src : "?", v.why);
        stats_add(c.delta);
        exec_real(real, argc, argv);
    }

    /* the toolchain binary itself (not elan's proxy) -- the identity describes it */
    char *lean = overlay ? xstrdup(real) : toolchain_lean(real);
    char id[65];
    if (!lean || compiler_identity(lean, overlay, id) < 0) {
        warnmsg("cannot identify the compiler behind %s; compiling without the cache", real);
        c.delta[ST_INTERNAL_ERROR]++;
        stats_add(c.delta);
        exec_real(real, argc, argv);
    }
    c.lean = lean;
    char *bin = path_dirname(lean);
    char *prefix = path_dirname(bin);
    /* Location strings to keep out of shared entries. Very short directory names (say "/a")
     * would match random bytes in binary artifacts, so those are left to the source path. */
    c.loc[0] = v.src[0] == '/' ? v.src : NULL;
    c.loc[1] = strlen(cwd) >= 6 ? cwd : NULL;
    c.loc[2] = overlay;
    c.loc[3] = strlen(prefix) >= 6 ? prefix : NULL;
    if (env_flag("LEANCC_RELATIVE_PATHS") && c.loc[0] && strcmp(cwd, "/") && path_has_prefix_dir(v.src, cwd))
        v.rel_src = v.src + strlen(cwd) + 1;

    key_trace = env_flag("LEANCC_DEBUG_KEY");
    sha256_ctx k;
    sha256_init(&k);
    kput(&k, 'V', "leancc-key-" LEANCC_FORMAT, strlen("leancc-key-" LEANCC_FORMAT));
    kput(&k, 'C', id, 64);
    kput(&k, 'A', v.flags.buf, v.flags.len);
    uint8_t d[32];
    sha256_buf(srcbuf, srclen, d);
    kput(&k, 'S', d, sizeof d);
    if (v.rel_src) kput(&k, 'R', v.rel_src, strlen(v.rel_src));
    else if (!tokenizable_path(v.src)) kput(&k, 'P', v.src, strlen(v.src));
    put_env(&k, "LEAN_PATH", cwd);
    put_env(&k, "LEAN_MANUAL_ROOT", cwd);
    put_env(&k, "LEAN_ABORT_ON_PANIC", cwd);
    size_t setuplen = 0;
    char *setup = read_file(v.setup, &setuplen);
    if (!setup || hash_setup(&k, setup, setuplen, &c.module) < 0) {
        c.delta[ST_BYPASS]++;
        log_event("bypass %s: unreadable or malformed --setup file", v.src);
        stats_add(c.delta);
        exec_real(real, argc, argv);
    }
    sha256_final(&k, d);
    hex_encode(d, 32, c.key0);
    free(setup);
    free(srcbuf);
    c.entry0 = data_path("objects/%.2s/%s", c.key0, c.key0);
    c.key = c.key0;

    struct manifest m;
    if (!cfg.recache) {
        enum hit_result r = lookup(&c, &m);
        if (r == HIT_SERVED) {
            finish_hit(&c, &m, false);
            return 0;
        }
        manifest_free(&m);
        if (r == HIT_IOERROR) c.delta[ST_INTERNAL_ERROR]++;
    }

    /* Miss: take the per-key lock so that concurrent builds of the same module compile it once. */
    char *lockdir = data_path("locks/%.2s", c.key0);
    c.lock_path = path_join(lockdir, c.key0);
    if (mkdir_p(lockdir) == 0) c.lock_fd = open(c.lock_path, O_RDWR | O_CREAT | O_CLOEXEC, 0666);
    bool waited = false;
    if (c.lock_fd >= 0 && flock(c.lock_fd, LOCK_EX | LOCK_NB) < 0) {
        if (errno == EWOULDBLOCK) {
            waited = true;
            log_event("waiting for a concurrent compile of %.16s %s", c.key0, c.module ? c.module : "?");
            while (flock(c.lock_fd, LOCK_EX) < 0 && errno == EINTR) {}
        } else {
            close(c.lock_fd);
            c.lock_fd = -1;
        }
    }
    if (c.lock_fd >= 0 && !cfg.recache) {
        enum hit_result r = lookup(&c, &m);
        if (r == HIT_SERVED) {
            unlock(&c, false);
            finish_hit(&c, &m, waited);
            return 0;
        }
        manifest_free(&m);
        if (waited) unlock(&c, false); /* the other compile failed or was elsewhere: do not serialise */
    }
    free(lockdir);
    return compile_and_store(&c);
}
