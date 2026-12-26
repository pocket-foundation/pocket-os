/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "tag_cache.h"
#include "music_lists.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAGC_MAGIC "pocket-musictags 3\n"   /* bump when the parser's output changes (2: ReplayGain, 3: UTF-8 in Latin-1 fields) */
#define TAGC_MAX   (32L * 1024 * 1024)
#define NNUM       11   /* numeric fields before the four text fields */
#define NFIELDS    (NNUM + 5)

static char   *g_buf;            /* the old cache file, lines NUL-terminated in place */
static char  **g_tab;            /* open-addressing index: line starts, keyed by path */
static size_t  g_mask;
static int     g_loaded, g_puts, g_parsed, g_hits;
static char   *g_out;            /* the next cache file */
static size_t  g_olen, g_ocap;

static uint64_t fnv(const char *s) {
    uint64_t h = 1469598103934665603ull;
    for (; *s; ++s) h = (h ^ (unsigned char)*s) * 1099511628211ull;
    return h;
}

/* Path field of a cache line (after the last tab), NULL if malformed. */
static const char *line_path(const char *l) {
    for (int i = 0; i < NFIELDS - 1; ++i) {
        l = strchr(l, '\t');
        if (!l) return NULL;
        l++;
    }
    return l;
}

static void tab_insert(char *line) {
    const char *p = line_path(line);
    if (!p || !p[0]) return;
    for (size_t i = fnv(p) & g_mask;; i = (i + 1) & g_mask)
        if (!g_tab[i]) { g_tab[i] = line; g_loaded++; return; }
}

void tagc_begin(void) {
    tagc_end();
    g_parsed = g_puts = g_hits = g_loaded = 0;
    char path[640];
    lists_conf_path("music_tags.cache", path, sizeof(path));
    FILE *fp = fopen(path, "rb");
    if (!fp) return;
    long sz = (fseek(fp, 0, SEEK_END) == 0) ? ftell(fp) : -1;
    if (sz <= 0 || sz > TAGC_MAX || fseek(fp, 0, SEEK_SET) != 0 || !(g_buf = malloc((size_t)sz + 1))) { fclose(fp); return; }
    size_t got = fread(g_buf, 1, (size_t)sz, fp);
    fclose(fp);
    g_buf[got] = '\0';
    size_t ml = strlen(TAGC_MAGIC), lines = 0;
    if (got < ml || memcmp(g_buf, TAGC_MAGIC, ml) != 0) { free(g_buf); g_buf = NULL; return; }
    for (size_t i = ml; i < got; ++i) lines += g_buf[i] == '\n';
    size_t n = 64;
    while (n < lines * 2) n *= 2;
    if (!(g_tab = calloc(n, sizeof(char *)))) { free(g_buf); g_buf = NULL; return; }
    g_mask = n - 1;
    for (char *l = g_buf + ml; *l;) {
        char *nl = strchr(l, '\n');
        if (!nl) break;                             /* a torn last line is ignored */
        *nl = '\0';
        tab_insert(l);
        l = nl + 1;
    }
}

static void field(char *dst, size_t cap, const char *s, const char *e) {
    size_t n = (size_t)(e - s);
    if (n >= cap) n = cap - 1;
    memcpy(dst, s, n);
    dst[n] = '\0';
}

int tagc_lookup(const char *path, int64_t size, int64_t mtime, mtag_t *out) {
    if (!g_tab) return 0;
    for (size_t i = fnv(path) & g_mask; g_tab[i]; i = (i + 1) & g_mask) {
        const char *l = g_tab[i], *p = line_path(l);
        if (!p || strcmp(p, path) != 0) continue;
        long long v[NNUM];
        char *e = (char *)l;
        for (int k = 0; k < NNUM; ++k) {
            v[k] = strtoll(e, &e, 10);
            if (*e != '\t') return 0;
            e++;
        }
        if (v[0] != size || v[1] != mtime) return 0;
        memset(out, 0, sizeof(*out));
        out->dur_sec = (int)v[2]; out->track = (int)v[3]; out->disc = (int)v[4]; out->year = (int)v[5];
        out->rg_flags = (int)v[6]; out->rg_track_cdb = (int)v[7]; out->rg_album_cdb = (int)v[8];
        out->rg_track_pk = (int)v[9]; out->rg_album_pk = (int)v[10];
        char *s[4] = {out->title, out->artist, out->album, out->albumartist};
        for (int k = 0; k < 4; ++k) {
            char *tb = strchr(e, '\t');
            if (!tb) return 0;
            field(s[k], MTAG_STR, e, tb);
            e = tb + 1;
        }
        g_hits++;
        return 1;
    }
    return 0;
}

static void out_add(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void out_add(const char *fmt, ...) {
    for (int tries = 0; tries < 2; ++tries) {
        va_list ap;
        va_start(ap, fmt);
        int w = vsnprintf(g_out ? g_out + g_olen : NULL, g_out ? g_ocap - g_olen : 0, fmt, ap);
        va_end(ap);
        if (w < 0) return;
        if (g_out && (size_t)w < g_ocap - g_olen) { g_olen += (size_t)w; return; }
        size_t nc = g_ocap ? g_ocap * 2 : 65536;
        while (nc < g_olen + (size_t)w + 1) nc *= 2;
        char *n = realloc(g_out, nc);
        if (!n) return;
        g_out = n;
        g_ocap = nc;
    }
}

void tagc_put(const char *path, int64_t size, int64_t mtime, const mtag_t *t, int parsed) {
    if (strchr(path, '\n') || (size_t)g_olen > (size_t)TAGC_MAX) return;
    if (!g_out) out_add("%s", TAGC_MAGIC);
    out_add("%" PRId64 "\t%" PRId64 "\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\t%s\t%s\t%s\t%s\n", size, mtime, t->dur_sec,
            t->track, t->disc, t->year, t->rg_flags, t->rg_track_cdb, t->rg_album_cdb, t->rg_track_pk, t->rg_album_pk,
            t->title, t->artist, t->album, t->albumartist, path);
    g_puts++;
    g_parsed += parsed ? 1 : 0;
}

int tagc_end(void) {
    int hits = g_hits;
    if (g_out && (g_parsed > 0 || g_puts != g_loaded)) {
        char path[640], tmp[660];
        lists_conf_path("music_tags.cache", path, sizeof(path));
        snprintf(tmp, sizeof(tmp), "%s.tmp", path);
        FILE *fp = fopen(tmp, "wb");
        if (fp) {
            int ok = fwrite(g_out, 1, g_olen, fp) == g_olen;
            ok = (fclose(fp) == 0) && ok;
            if (!ok || rename(tmp, path) != 0) { remove(tmp); fprintf(stderr, "pocket-musicd: could not write %s\n", path); }
        }
    }
    free(g_out); g_out = NULL; g_olen = g_ocap = 0;
    free(g_tab); g_tab = NULL; g_mask = 0;
    free(g_buf); g_buf = NULL;
    g_puts = g_parsed = g_loaded = g_hits = 0;
    return hits;
}
