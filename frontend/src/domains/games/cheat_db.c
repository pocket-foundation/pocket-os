/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/cheat_db.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <zlib.h>

static int is_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }

/* Same steps as pack-cheats.py norm_key(); a byte at a time (non-ASCII -> space). */
void cheat_norm_key(const char *name, char *out, size_t cap) {
    char a[512], b[512];
    size_t n = 0;
    /* lower-case; (...) and [...] groups become one space; & -> " and " */
    for (const char *p = name ? name : ""; *p && n + 6 < sizeof(a); ++p) {
        char close = *p == '(' ? ')' : (*p == '[' ? ']' : 0);
        if (close) {
            const char *e = strchr(p + 1, close);
            if (e) { a[n++] = ' '; p = e; continue; }
        }
        if (*p == '&') { memcpy(a + n, " and ", 5); n += 5; continue; }
        a[n++] = (char)tolower((unsigned char)*p);
    }
    a[n] = '\0';
    char *s = a;   /* strip */
    while (is_ws(*s)) ++s;
    size_t sl = strlen(s);
    while (sl > 0 && is_ws(s[sl - 1])) s[--sl] = '\0';
    /* "x, the" or "x, the - y" -> "the x" / "the x - y" (first match, as the lazy regex) */
    const char *src = s;
    for (size_t i = 0; i < sl; ++i) {
        if (s[i] != ',') continue;
        size_t j = i + 1;
        while (j < sl && is_ws(s[j])) ++j;
        if (strncmp(s + j, "the", 3) != 0) continue;
        size_t k = j + 3, m = k;
        while (m < sl && is_ws(s[m])) ++m;
        if (k != sl && !(m < sl && (s[m] == '-' || s[m] == ':'))) continue;
        snprintf(b, sizeof(b), "the %.*s%s", (int)i, s, s + k);
        src = b;
        break;
    }
    /* runs of anything but a-z0-9 -> one space, trimmed; then drop a leading "the " */
    size_t o = 0;
    int sp = 0;
    char t[512];
    for (const char *p = src; *p && o + 2 < sizeof(t); ++p) {
        unsigned char c = (unsigned char)*p;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            if (sp && o > 0) t[o++] = ' ';
            sp = 0;
            t[o++] = (char)c;
        } else sp = 1;
    }
    t[o] = '\0';
    const char *r = strncmp(t, "the ", 4) == 0 ? t + 4 : t;
    snprintf(out, cap, "%s", r);
}

const char *cheat_sys_for_tag(const char *tag) {
    static const char *const map[][2] = {
        {"snes", "snes"}, {"nes", "nes"}, {"fc", "nes"}, {"fds", "fds"},
        {"gb", "gb"}, {"gbc", "gbc"}, {"gba", "gba"}, {"md", "megadrive"}, {"gen", "megadrive"},
        {"sms", "mastersystem"}, {"gg", "gamegear"}, {"scd", "segacd"}, {"pce", "pcengine"},
        {"pcecd", "pcenginecd"}, {"psx", "psx"}, {"psp", "psp"}, {"ngp", "ngp"}, {"ngpc", "ngpc"}, {"ws", "wonderswan"},
        {"wsc", "wonderswancolor"}, {"2600", "atari2600"}, {"7800", "atari7800"}, {"lynx", "atarilynx"}, {"dc", "dreamcast"}, {"sat", "saturn"},
        {"nds", "nds"},
    };
    char lt[16] = "";
    for (size_t i = 0; tag && tag[i] && i + 1 < sizeof(lt); ++i) { lt[i] = (char)tolower((unsigned char)tag[i]); lt[i + 1] = '\0'; }
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i) if (strcmp(lt, map[i][0]) == 0) return map[i][1];
    return "";
}

const char *cheat_db_dir(void) {
    const char *d = getenv("POCKETOS_CHEATS_DIR");
    return d && d[0] ? d : "/usr/share/pocketos/cheats";
}

static char g_user_dir[300];
void cheat_db_set_user_dir(const char *dir) { snprintf(g_user_dir, sizeof(g_user_dir), "%s", dir ? dir : ""); }

static void db_path(const char *sys, const char *ext, char *out, size_t cap) {
    if (g_user_dir[0]) {   /* .idx decides, so both files come from one folder */
        snprintf(out, cap, "%.299s/%.40s.idx", g_user_dir, sys);
        if (access(out, R_OK) == 0) { snprintf(out, cap, "%.299s/%.40s.%s", g_user_dir, sys, ext); return; }
    }
    snprintf(out, cap, "%.400s/%.40s.%s", cheat_db_dir(), sys, ext);
}

int cheat_db_on_card(const char *sys) {
    char p[512];
    if (!g_user_dir[0]) return 0;
    snprintf(p, sizeof(p), "%.299s/%.40s.idx", g_user_dir, sys);
    return access(p, R_OK) == 0;
}

int cheat_db_has(const char *sys) {
    char p[512];
    if (!sys || !sys[0]) return 0;
    db_path(sys, "idx", p, sizeof(p));
    return access(p, R_OK) == 0;
}

/* "key\tname\toff\tplen\trlen\tcount" -> row; 0 when malformed. */
static int parse_row(char *line, char **key, cdb_row_t *row) {
    char *f[6];
    int n = 0;
    for (char *p = line; n < 6; ) {
        f[n++] = p;
        char *tab = strchr(p, '\t');
        if (!tab) break;
        *tab = '\0'; p = tab + 1;
    }
    if (n < 6) return 0;
    *key = f[0];
    if (row) {
        snprintf(row->name, sizeof(row->name), "%s", f[1]);
        row->off = atol(f[2]); row->plen = atol(f[3]); row->rlen = atol(f[4]);
        row->count = atoi(f[5]); row->close = 0; row->score = 0;
    }
    return 1;
}

/* Line starting at the first line start >= pos; *start / *next get its bounds. */
static int line_from(FILE *fp, long pos, char *buf, size_t cap, long *start) {
    if (fseek(fp, pos > 0 ? pos - 1 : 0, SEEK_SET) != 0) return 0;
    long at = pos > 0 ? pos - 1 : 0;
    if (pos > 0) {
        int c;
        while ((c = fgetc(fp)) != EOF) { ++at; if (c == '\n') break; }
        if (c == EOF) return 0;
    }
    *start = at;
    if (!fgets(buf, (int)cap, fp)) return 0;
    buf[strcspn(buf, "\r\n")] = '\0';
    return 1;
}

int cheat_db_lookup(const char *sys, const char *key, cdb_row_t *rows, int max) {
    char p[512], line[512], *k;
    if (!sys || !sys[0] || !key || !key[0]) return 0;
    db_path(sys, "idx", p, sizeof(p));
    FILE *fp = fopen(p, "r");
    if (!fp) return 0;
    fseek(fp, 0, SEEK_END);
    long lo = 0, hi = ftell(fp), s;
    while (lo < hi) {   /* first line whose key >= `key` starts at the first line start >= lo */
        long mid = lo + (hi - lo) / 2;
        if (!line_from(fp, mid, line, sizeof(line), &s)) { hi = mid; continue; }
        long len = (long)strlen(line) + 1;
        if (!parse_row(line, &k, NULL) || strcmp(k, key) < 0) lo = s + len;
        else hi = mid;
    }
    int n = 0;
    if (line_from(fp, lo, line, sizeof(line), &s)) {
        do {
            cdb_row_t r;
            if (!parse_row(line, &k, &r) || strcmp(k, key) != 0) break;
            if (n < max) rows[n++] = r;
            if (!fgets(line, sizeof(line), fp)) break;
            line[strcspn(line, "\r\n")] = '\0';
        } while (1);
    }
    fclose(fp);
    return n;
}

/* ---- ranking ---- */
static int has_format_tag(const char *name) {
    static const char *const tags[] = {"game genie", "gamegenie", "action replay", "gameshark", "game shark",
                                       "code breaker", "codebreaker", "rumbles", "xploder", "goldfinger", "game buster"};
    char low[CDB_NAME];
    size_t i = 0;
    for (; name[i] && i + 1 < sizeof(low); ++i) low[i] = (char)tolower((unsigned char)name[i]);
    low[i] = '\0';
    for (const char *p = strchr(low, '('); p; p = strchr(p + 1, '(')) {
        const char *e = strchr(p, ')');
        if (!e) break;
        for (size_t t = 0; t < sizeof(tags) / sizeof(tags[0]); ++t) {
            const char *h = strstr(p, tags[t]);
            if (h && h < e) return 1;
        }
    }
    return 0;
}

/* Region of a name: 1 usa, 2 world, 3 europe, 4 japan, 0 none. GoodTools
 * codes ((U), (E), (J), (W), (UE), (JU)) and No-Intro words both count. */
static int region_of(const char *name) {
    static const char *const words[][2] = {
        {"usa", "1"}, {"u", "1"}, {"us", "1"}, {"eu", "3"}, {"jp", "4"}, {"ue", "1"}, {"ju", "1"}, {"world", "2"}, {"w", "2"},
        {"europe", "3"}, {"e", "3"}, {"japan", "4"}, {"j", "4"},
    };
    for (const char *p = strchr(name, '('); p; p = strchr(p + 1, '(')) {
        const char *e = strchr(p, ')');
        if (!e) break;
        const char *w = p + 1;
        while (w < e) {   /* comma separated words of the group */
            while (w < e && (*w == ' ' || *w == ',')) ++w;
            const char *we = w;
            while (we < e && *we != ',') ++we;
            size_t wl = (size_t)(we - w);
            while (wl > 0 && w[wl - 1] == ' ') --wl;
            for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); ++i)
                if (strlen(words[i][0]) == wl && strncasecmp(w, words[i][0], wl) == 0) return words[i][1][0] - '0';
            w = we;
        }
    }
    return 0;
}

int cheat_db_same_release(const char *rom_stem, const char *name) {
    int r = region_of(rom_stem);
    return strcmp(rom_stem, name) == 0 || (r && r == region_of(name));
}

int cheat_db_best(const char *rom_stem, const cdb_row_t *rows, int n) {
    int best = -1, rr = region_of(rom_stem ? rom_stem : "");
    long bs = 0;
    for (int i = 0; i < n; ++i) {
        if (rom_stem && strcmp(rows[i].name, rom_stem) == 0) return i;   /* exact stem */
        int reg = region_of(rows[i].name);
        long s = (has_format_tag(rows[i].name) ? 0 : 4000000L)
               + (rr && reg == rr ? 2000000L : 0)
               + (reg ? (5 - reg) : 0) * 200000L
               + (rows[i].count < 199999 ? rows[i].count : 199999);
        if (best < 0 || s > bs) { best = i; bs = s; }
    }
    return best;
}

/* ---- whole-index scans (fuzzy match, picker search) ---- */
static char *g_idx;
static char  g_idx_sys[40];

static char *idx_load(const char *sys) {
    if (g_idx && strcmp(g_idx_sys, sys) == 0) return g_idx;
    cheat_db_search_end();
    char p[512];
    db_path(sys, "idx", p, sizeof(p));
    FILE *fp = fopen(p, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *buf = sz > 0 ? malloc((size_t)sz + 1) : NULL;
    if (buf && fread(buf, 1, (size_t)sz, fp) == (size_t)sz) buf[sz] = '\0';
    else { free(buf); buf = NULL; }
    fclose(fp);
    g_idx = buf;
    snprintf(g_idx_sys, sizeof(g_idx_sys), "%s", sys);
    return g_idx;
}

void cheat_db_search_end(void) { free(g_idx); g_idx = NULL; g_idx_sys[0] = '\0'; }

static int split_words(const char *key, const char **w, int *wl, int max) {
    int n = 0;
    for (const char *p = key; *p && n < max; ) {
        while (*p == ' ') ++p;
        if (!*p) break;
        const char *e = strchr(p, ' ');
        if (!e) e = p + strlen(p);
        w[n] = p; wl[n] = (int)(e - p); ++n;
        p = e;
    }
    return n;
}

static int word_in(const char *w, int l, const char *const *v, const int *vl, int n) {
    for (int i = 0; i < n; ++i) if (vl[i] == l && strncmp(v[i], w, (size_t)l) == 0) return 1;
    return 0;
}

static void keep_best(cdb_row_t *rows, int *n, int max, const cdb_row_t *r) {
    int at = *n;
    while (at > 0 && (rows[at - 1].score < r->score || (rows[at - 1].score == r->score && rows[at - 1].count < r->count))) --at;
    if (at >= max) return;
    int last = *n < max ? *n : max - 1;
    memmove(&rows[at + 1], &rows[at], (size_t)(last - at) * sizeof(*rows));
    rows[at] = *r;
    if (*n < max) ++*n;
}

/* Calls fn for every line of the (cached) index; fn returns a score > 0 to keep. */
static int scan(const char *sys, int (*fn)(const char *key, const void *arg), const void *arg,
                cdb_row_t *rows, int max) {
    char *idx = idx_load(sys), line[512], *k;
    int n = 0;
    if (!idx) return 0;
    for (char *p = idx; *p; ) {
        char *e = strchr(p, '\n');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        if (l < sizeof(line)) {
            memcpy(line, p, l); line[l] = '\0';
            cdb_row_t r;
            if (parse_row(line, &k, &r) && (r.score = fn(k, arg)) > 0) { r.close = 1; keep_best(rows, &n, max, &r); }
        }
        p = e ? e + 1 : p + l;
    }
    return n;
}

static int jaccard(const char *key, const void *arg) {
    const char *a[24], *b[24];
    int al[24], bl[24];
    int na = split_words((const char *)arg, a, al, 24), nb = split_words(key, b, bl, 24), both = 0;
    if (!na || !nb) return 0;
    for (int i = 0; i < na; ++i) if (!word_in(a[i], al[i], a, al, i) && word_in(a[i], al[i], b, bl, nb)) ++both;
    int ua = 0, ub = 0;
    for (int i = 0; i < na; ++i) ua += !word_in(a[i], al[i], a, al, i);
    for (int i = 0; i < nb; ++i) ub += !word_in(b[i], bl[i], b, bl, i);
    int s = both * 1000 / (ua + ub - both);
    return s >= 500 ? s : 0;
}

static int contains_all(const char *key, const void *arg) {
    const char *q[12];
    int ql[12], n = split_words((const char *)arg, q, ql, 12);
    char w[64];
    for (int i = 0; i < n; ++i) {
        snprintf(w, sizeof(w), "%.*s", ql[i], q[i]);
        if (!strstr(key, w)) return 0;
    }
    return n > 0 ? 1 : 0;
}

int cheat_db_fuzzy(const char *sys, const char *key, cdb_row_t *rows, int max) {
    if (!cheat_db_has(sys) || !key || !key[0]) return 0;
    int n = scan(sys, jaccard, key, rows, max);
    cheat_db_search_end();   /* one scan per session: give the memory back */
    return n;
}

int cheat_db_search(const char *sys, const char *query, cdb_row_t *rows, int max) {
    char q[128];
    cheat_norm_key(query, q, sizeof(q));
    if (!q[0]) return 0;
    int n = scan(sys, contains_all, q, rows, max);
    for (int i = 0; i < n; ++i) rows[i].close = 0;
    return n;
}

char *cheat_db_read(const char *sys, const char *name, size_t *len) {
    cdb_row_t rows[32];
    char key[256], p[512];
    cheat_norm_key(name, key, sizeof(key));
    int n = cheat_db_lookup(sys, key, rows, 32), at = -1;
    for (int i = 0; i < n; ++i) if (strcmp(rows[i].name, name) == 0) { at = i; break; }
    if (at < 0 || rows[at].plen <= 0 || rows[at].rlen <= 0 || rows[at].rlen > 8L * 1024 * 1024) return NULL;
    db_path(sys, "pak", p, sizeof(p));
    FILE *fp = fopen(p, "rb");
    if (!fp) return NULL;
    unsigned char *z = malloc((size_t)rows[at].plen);
    char *out = malloc((size_t)rows[at].rlen + 1);
    uLongf dl = (uLongf)rows[at].rlen;
    int ok = z && out && fseek(fp, rows[at].off, SEEK_SET) == 0
          && fread(z, 1, (size_t)rows[at].plen, fp) == (size_t)rows[at].plen
          && uncompress((Bytef *)out, &dl, z, (uLong)rows[at].plen) == Z_OK;
    fclose(fp);
    free(z);
    if (!ok) { free(out); return NULL; }
    out[dl] = '\0';
    if (len) *len = (size_t)dl;
    return out;
}
