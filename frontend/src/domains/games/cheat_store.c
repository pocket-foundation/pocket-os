/* SPDX-License-Identifier: AGPL-3.0-only */
/* Cheat list, matching and precedence (docs/ux/cheats.md §8). Files: cheat_store_io.c. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/cheat_store.h"
#include "domains/games/cheat_store_priv.h"
#include "domains/games/cheat_psp_id.h"
#include "domains/games/cheat_sat_id.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

cs_session_t g_cheat_session;

static void clear_entries(void) {
    for (int i = 0; i < S.n; ++i) free(S.e[i].code);
    S.n = 0; S.total = 0;
}

static cs_entry_t *push_entry(void) {
    if (S.n >= CS_MAX) return NULL;
    if (S.n >= S.cap) {
        int nc = S.cap ? S.cap * 2 : 64;
        if (nc > CS_MAX) nc = CS_MAX;
        cs_entry_t *ne = realloc(S.e, (size_t)nc * sizeof(*ne));
        if (!ne) return NULL;
        S.e = ne; S.cap = nc;
    }
    cs_entry_t *e = &S.e[S.n++];
    memset(e, 0, sizeof(*e));
    return e;
}

static void unquote(const char *s, char *out, size_t cap) {
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '"') s++;
    size_t j = 0;
    while (*s && *s != '"' && *s != '\n' && *s != '\r' && j + 1 < cap) out[j++] = *s++;
    while (j > 0 && (out[j - 1] == ' ' || out[j - 1] == '\t')) --j;
    out[j] = '\0';
}

/* Takes cur->code over. */
static void flush(cs_entry_t *cur, int from) {
    cs_entry_t *e = NULL;
    if (!cur->code) cur->code = strdup("");
    if (cur->code && (cur->code[0] || cur->desc[0])) { S.total++; e = push_entry(); }
    if (!e) { free(cur->code); return; }
    *e = *cur;
    e->from = (unsigned char)from;
    e->kind = cur->code[0] ? CS_CHEAT : CS_SECTION;
    if (e->kind == CS_CHEAT && !e->desc[0]) snprintf(e->desc, sizeof(e->desc), "Cheat %d", S.total);
}

/* RetroArch .cht text: cheatN_desc / _code lines in index order. Entries
 * without a code become section labels. Codes are kept whole: a psp code can be
 * 20 lines joined by +, and half a code would write rubbish into the game.
 * Returns the entries added. */
int cs_parse(const char *buf, int from) {
    cs_entry_t cur;
    memset(&cur, 0, sizeof(cur));
    int idx = -1, before = S.n;
    for (const char *p = buf; p && *p; ) {
        const char *s = p, *nl = strchr(p, '\n'), *end = nl ? nl : p + strlen(p);
        p = nl ? nl + 1 : NULL;
        while (*s == ' ' || *s == '\t') ++s;
        if (strncmp(s, "cheat", 5) != 0 || !isdigit((unsigned char)s[5])) continue;
        const char *eq = memchr(s, '=', (size_t)(end - s));
        if (!eq) continue;
        int i = atoi(s + 5);
        if (i != idx) { flush(&cur, from); memset(&cur, 0, sizeof(cur)); idx = i; }
        const char *u = strchr(s + 5, '_');
        if (!u || u > eq) continue;
        if (strncmp(u, "_desc", 5) == 0)      unquote(eq + 1, cur.desc, sizeof(cur.desc));
        else if (strncmp(u, "_code", 5) == 0) {
            size_t cap = (size_t)(end - eq) + 1;
            free(cur.code);
            if ((cur.code = malloc(cap))) unquote(eq + 1, cur.code, cap);
        }
    }
    flush(&cur, from);
    return S.n - before;
}

/* ---- on-list by code, then description ---- */
static int find_entry(const char *code, size_t cl, const char *desc, int mine_only) {
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < S.n; ++i) {
            const cs_entry_t *e = &S.e[i];
            if (e->kind != CS_CHEAT || e->on || (mine_only && e->from != CS_FROM_MINE)) continue;
            if (pass == 0 && cl && strncmp(e->code, code, cl) == 0 && !e->code[cl]) return i;
            if (pass == 1 && desc && desc[0] && strcmp(e->desc, desc) == 0) return i;
        }
    return -1;
}

void cs_apply_on_line(const char *v) {
    char desc[CS_DESC] = "";
    if (strncmp(v, "mine:", 5) == 0) {
        snprintf(desc, sizeof(desc), "%s", v + 5);
        int i = find_entry(NULL, 0, desc, 1);
        if (i >= 0) S.e[i].on = 1;
        return;
    }
    const char *bar = strchr(v, '|');
    size_t cl = bar ? (size_t)(bar - v) : strlen(v);
    if (bar) snprintf(desc, sizeof(desc), "%s", bar + 1);
    int i = find_entry(v, cl, desc, 0);
    if (i >= 0) S.e[i].on = 1;
}

/* Remember the on-list as "code|desc" lines (heap, NUL-separated, "" ends). */
static char *on_list(void) {
    size_t cap = 1;
    for (int i = 0; i < S.n; ++i) if (S.e[i].on) cap += strlen(S.e[i].code) + strlen(S.e[i].desc) + 2;
    char *b = malloc(cap), *w = b;
    if (!b) return NULL;
    for (int i = 0; i < S.n; ++i)
        if (S.e[i].on) w += sprintf(w, "%s|%s", S.e[i].code, S.e[i].desc) + 1;
    *w = '\0';
    return b;
}

static void restore(char *list) {
    if (!list) return;
    for (char *p = list; *p; p += strlen(p) + 1) cs_apply_on_line(p);
    free(list);
}

/* ---- building the list ---- */
static void auto_match(void) {
    cdb_row_t rows[32];
    char key[256];
    S.ncand = 0;
    if (!S.has_db) return;
    /* psp codes belong to one release: only the disc id picks a file by itself,
     * a title only offers files. */
    int psp = strcmp(S.sys, "psp") == 0, sure = 1, n = 0;
    if (psp && cheat_psp_id(S.path, key, sizeof(key))) n = cheat_db_lookup(S.sys, key, rows, 32);
    if (n == 0) {
        cheat_norm_key(S.stem, key, sizeof(key));
        n = cheat_db_lookup(S.sys, key, rows, 32);
        sure = !psp;
    }
    int sat = strcmp(S.sys, "saturn") == 0;
    char stem[sizeof(S.stem) + 12];
    snprintf(stem, sizeof(stem), "%s%s", S.stem, sat ? cheat_sat_region(S.path) : "");   /* the disc knows, whatever its file is called */
    if (n > 0) {
        for (int left = n; left > 0 && S.ncand < CS_CANDS; --left) {   /* best first: the auto pick, then by rank */
            int b = cheat_db_best(stem, rows, left);
            S.cand[S.ncand] = rows[b];
            S.cand[S.ncand++].close = !sure;
            rows[b] = rows[left - 1];
        }
        /* dreamcast and saturn codes are places in memory, other ones in each region: only the same region is taken automatically */
        if ((sat || strcmp(S.sys, "dreamcast") == 0) && !cheat_db_same_release(stem, S.cand[0].name)) sure = 0;
        for (int i = 0; !sure && i < S.ncand; ++i) S.cand[i].close = 1;
        if (sure) snprintf(S.file, sizeof(S.file), "%s", S.cand[0].name);
        return;
    }
    S.ncand = cheat_db_fuzzy(S.sys, key, S.cand, CS_CANDS);   /* never auto-applied */
}

const char *cheat_store_other_region(void) {
    static const char *const R[3][2] = {{"(USA", "American"}, {"(Europe", "European"}, {"(Japan", "Japanese"}};
    const char *own = strcmp(S.sys, "saturn") == 0 ? cheat_sat_region(S.path) : strcmp(S.sys, "dreamcast") == 0 ? strchr(S.stem, '(') : "";
    for (int r = 0; own && S.ncand && r < 3; ++r) {
        if (!strstr(own, R[r][0])) continue;
        for (int i = 0; i < S.ncand; ++i) if (strstr(S.cand[i].name, R[r][0] + 1) || strstr(S.cand[i].name, "(World")) return NULL;
        return R[r][1];
    }
    return NULL;
}

static int load_db(const char *name) {
    size_t len = 0;
    char *buf = name && name[0] ? cheat_db_read(S.sys, name, &len) : NULL;
    if (!buf) return 0;
    cs_parse(buf, CS_FROM_DB);
    free(buf);
    snprintf(S.file, sizeof(S.file), "%s", name);
    return 1;
}

static void build_list(void) {
    clear_entries();
    S.user = 0;
    if (S.src != CS_SRC_PICK) S.file[0] = '\0';
    if (S.src == CS_SRC_PICK && load_db(S.picked)) {
        /* an explicit pick wins over everything else */
    } else if (cs_read_user_file()) {
        S.user = 1;
    } else if (S.src != CS_SRC_NONE) {
        if (!S.matched) { auto_match(); S.matched = 1; }
        if (S.file[0] && !load_db(S.file)) S.file[0] = '\0';
    }
    S.file_entries = S.n;
    cs_read_mine();
}

void cheat_store_begin(const char *base, const char *tag, const char *stem, const char *path, int supported) {
    cheat_store_end();
    snprintf(S.base, sizeof(S.base), "%s", base ? base : "");
    snprintf(S.tag, sizeof(S.tag), "%s", tag ? tag : "");
    snprintf(S.stem, sizeof(S.stem), "%s", stem ? stem : "");
    snprintf(S.path, sizeof(S.path), "%s", path ? path : "");
    snprintf(S.sys, sizeof(S.sys), "%s", cheat_sys_for_tag(tag));
    S.supported = supported;
    S.active = 1;
    S.ask = 1;
    cs_read_state();            /* one small file; nothing else at game start */
    if (S.start && supported) {
        cheat_store_ensure();
        int on = cheat_store_on_count();
        if (on > 0) snprintf(S.start_msg, sizeof(S.start_msg), on == 1 ? "1 cheat on from last time" : "%d cheats on from last time", on);
    }
}

void cheat_store_ensure(void) {
    if (!S.active || S.loaded) return;
    S.loaded = 1;
    cs_read_conf();
    char dir[300];   /* the card the game is on, else the first card */
    snprintf(dir, sizeof(dir), "%.220s/.pocketos/cheats/db", S.base[0] ? S.base : "/mnt/SD1");
    cheat_db_set_user_dir(dir);
    if (!cheat_db_has(S.sys)) cheat_db_set_user_dir("/mnt/SD1/.pocketos/cheats/db");
    S.has_db = cheat_db_has(S.sys);
    S.db_card = cheat_db_on_card(S.sys);
    if (!S.supported) return;
    build_list();
    restore(S.pending_on);
    S.pending_on = NULL;
}

void cheat_store_end(void) {
    if (S.active) cheat_store_save_state();
    clear_entries();
    free(S.e);
    free(S.pending_on);
    memset(&S, 0, sizeof(S));
}

const char *cheat_store_take_start_msg(void) {
    static char m[64];
    if (!S.start_msg[0]) return NULL;
    snprintf(m, sizeof(m), "%s", S.start_msg);
    S.start_msg[0] = '\0';
    return m;
}

int cheat_store_supported(void) { return S.supported; }
const char *cheat_store_sys(void) { return S.sys; }
const char *cheat_store_stem(void) { return S.stem; }
int cheat_store_count(void) { return S.n; }
cs_entry_t *cheat_store_get(int i) { return (i >= 0 && i < S.n) ? &S.e[i] : NULL; }
int cheat_store_total(void) { return S.total; }

static int count_where(int from, int only_on) {
    int c = 0;
    for (int i = 0; i < S.n; ++i)
        if (S.e[i].kind == CS_CHEAT && (from < 0 || (from == CS_FROM_MINE) == (S.e[i].from == CS_FROM_MINE)) && (!only_on || S.e[i].on)) ++c;
    return c;
}
int cheat_store_on_count(void) { return count_where(-1, 1); }
int cheat_store_mine_count(void) { return count_where(CS_FROM_MINE, 0); }
int cheat_store_file_count(void) { return count_where(CS_FROM_DB, 0); }

void cheat_store_set_on(int i, int on) {
    if (i < 0 || i >= S.n || S.e[i].kind != CS_CHEAT || S.e[i].on == (on != 0)) return;
    S.e[i].on = (unsigned char)(on != 0);
    S.dirty = 1;
}

void cheat_store_all_off(void) {
    for (int i = 0; i < S.n; ++i) if (S.e[i].on) { S.e[i].on = 0; S.dirty = 1; }
}

int cheat_store_value(char *out, size_t cap) {
    cheat_store_ensure();
    int on = cheat_store_on_count(), file = cheat_store_file_count(), mine = cheat_store_mine_count();
    if (!S.supported)  { snprintf(out, cap, "Not supported"); return 0; }
    if (on > 0)        { snprintf(out, cap, "%d on", on); return 1; }
    if (file > 0)      snprintf(out, cap, "%d available", file);
    else if (S.src == CS_SRC_AUTO && !S.user && S.ncand > 0 && !S.file[0]) snprintf(out, cap, "Pick a match");
    else if (mine > 0) snprintf(out, cap, "%d of mine", mine);
    else               snprintf(out, cap, "None");
    return 0;
}

const char *cheat_store_file_label(void) {
    if (S.user) return "SD card";
    return S.file[0] ? S.file : "None";
}
int cheat_store_from_sd(void) { return S.user; }
int cheat_store_db_on_card(void) { return S.db_card; }
int cheat_store_cands(const cdb_row_t **rows) { *rows = S.cand; return S.ncand; }

void cheat_store_pick(const char *name) {
    char *keep = on_list();
    S.src = name && name[0] ? CS_SRC_PICK : CS_SRC_NONE;
    snprintf(S.picked, sizeof(S.picked), "%s", name ? name : "");
    if (S.src == CS_SRC_PICK) snprintf(S.file, sizeof(S.file), "%s", name);
    build_list();
    restore(keep);
    S.dirty = 1;
}

int cheat_store_opt(int which) {
    if (which == CSO_START) return S.start;
    if (which == CSO_ASK) return S.ask;
    if (which == CSO_WARN) return S.warn;
    return S.codes;
}

void cheat_store_set_opt(int which, int v) {
    v = v != 0;
    if (which == CSO_START || which == CSO_ASK) {
        int *p = which == CSO_START ? &S.start : &S.ask;
        if (*p != v) { *p = v; S.dirty = 1; }
        return;
    }
    int *p = which == CSO_WARN ? &S.warn : &S.codes;
    if (*p != v) { *p = v; cs_write_conf(); }
}

static void clean(char *dst, size_t cap, const char *src, int code) {
    size_t j = 0;
    for (const char *p = src ? src : ""; *p && j + 1 < cap; ++p) {
        char c = *p;
        if (c == '"' || c == '\n' || c == '\r' || c == '\t') continue;
        if (code) {
            if (c == ' ' && (p[1] == '+' || (j > 0 && dst[j - 1] == '+'))) continue;   /* trim around + */
            c = (char)toupper((unsigned char)c);
        }
        dst[j++] = c;
    }
    while (j > 0 && dst[j - 1] == ' ') --j;
    dst[j] = '\0';
}

static char *clean_code(const char *code) {
    size_t cap = strlen(code ? code : "") + 1;
    char *c = malloc(cap);
    if (c) clean(c, cap, code, 1);
    return c;
}

int cheat_store_add_mine(const char *desc, const char *code, int on) {
    char *own = clean_code(code);
    cs_entry_t *e = own ? push_entry() : NULL;
    if (!e) { free(own); return -1; }
    e->code = own;
    clean(e->desc, sizeof(e->desc), desc, 0);
    if (!e->desc[0]) snprintf(e->desc, sizeof(e->desc), "My code %d", cheat_store_mine_count() + 1);
    e->kind = CS_CHEAT; e->from = CS_FROM_MINE; e->on = (unsigned char)(on != 0);
    if (on) S.dirty = 1;
    cs_write_mine();
    return S.n - 1;
}

int cheat_store_edit_mine(int i, const char *desc, const char *code) {
    if (i < 0 || i >= S.n || S.e[i].from != CS_FROM_MINE) return -1;
    char *own = clean_code(code ? code : S.e[i].code);
    if (!own) return -1;
    free(S.e[i].code);
    S.e[i].code = own;
    clean(S.e[i].desc, sizeof(S.e[i].desc), desc, 0);
    if (S.e[i].on) S.dirty = 1;
    cs_write_mine();
    return i;
}

int cheat_store_delete_mine(int i) {
    if (i < 0 || i >= S.n || S.e[i].from != CS_FROM_MINE) return -1;
    if (S.e[i].on) S.dirty = 1;
    free(S.e[i].code);
    memmove(&S.e[i], &S.e[i + 1], (size_t)(S.n - i - 1) * sizeof(S.e[0]));
    S.n--;
    cs_write_mine();
    return 0;
}

void cheat_store_give(void (*set)(unsigned, bool, const char *)) {   /* docs/ux/cheats.md §7 */
    unsigned idx = 0;
    for (int i = 0; i < cheat_store_count(); ++i) {
        const cs_entry_t *c = cheat_store_get(i);
        if (c->on && c->kind == CS_CHEAT && c->code[0]) set(idx++, true, c->code);
    }
}
