/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/recents.h"
#include "core/prefs.h"
#include "core/companion.h"
#include "core/fsx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static recent_item_t g_items[RECENTS_MAX];
static int           g_count  = 0;
static int           g_loaded = 0;
static unsigned      g_rev = 1, g_clear_gen = 0;

/* Before 2026-12-27: in the system slot, so an update (it starts the other slot) began with an empty list. Still read once. */
static void old_path(char *out, size_t cap) {
    const char *home = getenv("HOME");
    snprintf(out, cap, "%s/.config/pocketos/recents.tsv", home && home[0] ? home : "/tmp");
}

static void recents_path(char *out, size_t cap) {
    /* POCKETOS_RECENTS=<file> overrides the history file (snapshot runs and tests use a throwaway file). */
    const char *ov = getenv("POCKETOS_RECENTS");
    if (ov && ov[0]) { snprintf(out, cap, "%s", ov); return; }
    char dir[544];
    prefs_dir(dir, sizeof(dir));   /* on the card beside settings.conf: updates never touch it */
    snprintf(out, cap, "%.500s/recents.tsv", dir);
}

static void clean_field(char *dst, size_t cap, const char *src) {
    if (!cap) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < cap; ++i) {
        char c = src[i];
        dst[j++] = (c == '\t' || c == '\n' || c == '\r') ? ' ' : c;
    }
    dst[j] = '\0';
}

/* Next tab-separated field of a line (modifies it); NULL past the end. */
static char *next_field(char **s) {
    if (!*s) return NULL;
    char *f = *s, *t = strchr(f, '\t');
    if (t) { *t = '\0'; *s = t + 1; } else *s = NULL;
    return f;
}

static void save_all(void);

/* Line format: cat \t ts \t title \t sub \t path [\t prog]   (prog added 2026-12; older files load) */
static void ensure_loaded(void) {
    if (g_loaded) return;
    g_loaded = 1;
    char p[544];
    recents_path(p, sizeof(p));
    FILE *fp = fopen(p, "r");
    int moved = 0;
    if (!fp && !getenv("POCKETOS_RECENTS")) { old_path(p, sizeof(p)); fp = fopen(p, "r"); moved = fp != NULL; }
    if (!fp) return;
    static char line[RECENTS_PATH_MAX + 512];   /* title 64 + sub 80 + path + numbers; old files: shorter */
    int dropped = 0;
    while (g_count < RECENTS_MAX && fgets(line, sizeof(line), fp)) {
        if (!strchr(line, '\n') && !feof(fp)) {   /* longer than any row written: skip all of it */
            int c;
            while ((c = fgetc(fp)) != EOF && c != '\n') {}
            continue;
        }
        line[strcspn(line, "\r\n")] = '\0';
        char *s = line, *f[6] = {0};
        for (int i = 0; i < 6; ++i) f[i] = next_field(&s);
        int cat = f[0] ? atoi(f[0]) : 0;
        if (cat < REC_GAME || cat > REC_CAT_LAST || !f[1] || !f[2] || !f[2][0]) continue;
        if (!recents_in_library((rec_cat_t)cat, f[4])) { dropped = 1; continue; }   /* recorded before the rule */
        recent_item_t *it = &g_items[g_count++];
        memset(it, 0, sizeof(*it));
        it->cat = (rec_cat_t)cat;
        it->ts = (time_t)strtoll(f[1], NULL, 10);
        snprintf(it->title, sizeof(it->title), "%s", f[2]);
        snprintf(it->sub, sizeof(it->sub), "%s", (f[3] && strcmp(f[3], "-") != 0) ? f[3] : "");
        snprintf(it->path, sizeof(it->path), "%s", f[4] ? f[4] : "");
        it->prog = (f[5] && f[5][0]) ? atoi(f[5]) : RECENTS_PROG_NONE;
        if (it->prog < RECENTS_PROG_NONE || it->prog > RECENTS_PROG_DONE) it->prog = RECENTS_PROG_NONE;
    }
    fclose(fp);
    if (dropped || moved) save_all();
}

int recents_in_library(rec_cat_t cat, const char *path) {
    if (path && strstr(path, "/netfs-cache/")) return 0;   /* a network place's temporary copy: never history */
    if (cat != REC_MUSIC && cat != REC_VIDEO) return 1;
    if (!path || !path[0]) return 1;
    const char *root = getenv(cat == REC_MUSIC ? "POCKET_MUSIC_DIR" : "POCKET_VIDEO_DIR");
    if (!root || !root[0]) return 1;
    size_t n = strlen(root);
    while (n > 1 && root[n - 1] == '/') --n;
    return strncmp(path, root, n) == 0 && (path[n] == '/' || path[n] == '\0');
}

static void save_all(void) {
    g_rev++;
    char p[544];
    recents_path(p, sizeof(p));
    fsx_out_t o;
    FILE *fp = fsx_begin(&o, p);
    if (!fp) return;
    for (int i = 0; i < g_count; ++i) {
        const recent_item_t *it = &g_items[i];
        fprintf(fp, "%d\t%lld\t%s\t%s\t%s\t%d\n", (int)it->cat, (long long)it->ts, it->title,
                it->sub[0] ? it->sub : "-", it->path, it->prog);
    }
    fsx_commit(&o, 0);
}

int recents_paused(void) { return prefs_get()->incognito != 0; }
unsigned recents_rev(void) { return g_rev; }
unsigned recents_clear_gen(void) { return g_clear_gen; }

static int is_comic(const char *path) {
    const char *e = path ? strrchr(path, '.') : NULL;
    return e && (!strcasecmp(e, ".cbz") || !strcasecmp(e, ".cbr") || !strcasecmp(e, ".cb7"));
}

static int find_item(rec_cat_t cat, const char *title, const char *path) {
    for (int i = 0; i < g_count; ++i) {
        if (g_items[i].cat != cat) continue;
        if (path && path[0] && g_items[i].path[0]) { if (strcmp(g_items[i].path, path) == 0) return i; continue; }
        if (title && strcmp(g_items[i].title, title) == 0) return i;
    }
    return -1;
}

void recents_add(rec_cat_t cat, const char *title, const char *sub, const char *path) {
    if (!title || !title[0] || recents_paused() || !recents_in_library(cat, path)) return;
    ensure_loaded();
    if (cat == REC_BOOK && is_comic(path)) cat = REC_COMIC;
    recent_item_t item;
    memset(&item, 0, sizeof(item));
    item.cat = cat;
    item.ts = time(NULL);
    item.prog = RECENTS_PROG_NONE;
    clean_field(item.title, sizeof(item.title), title);
    clean_field(item.sub, sizeof(item.sub), sub ? sub : "");
    clean_field(item.path, sizeof(item.path), path ? path : "");

    int found = find_item(cat, item.title, item.path);
    if (found >= 0) item.prog = g_items[found].prog;   /* a restart keeps the last known position */
    int move_n = (found >= 0) ? found : (g_count < RECENTS_MAX ? g_count : RECENTS_MAX - 1);
    if (found < 0 && g_count < RECENTS_MAX) g_count++;
    if (move_n > 0) memmove(&g_items[1], &g_items[0], (size_t)move_n * sizeof(recent_item_t));
    g_items[0] = item;
    save_all();
}

void recents_progress(rec_cat_t cat, const char *path, int permille) {
    if (!path || !path[0] || recents_paused()) return;
    ensure_loaded();
    if (cat == REC_BOOK && is_comic(path)) cat = REC_COMIC;
    if (permille < RECENTS_PROG_NONE) permille = RECENTS_PROG_NONE;
    if (permille > RECENTS_PROG_DONE) permille = RECENTS_PROG_DONE;
    char clean[RECENTS_PATH_MAX];
    clean_field(clean, sizeof(clean), path);
    int i = find_item(cat, NULL, clean);
    if (i < 0 || g_items[i].prog == permille) return;
    g_items[i].prog = permille;
    save_all();
}

void recents_remove(int idx) {
    ensure_loaded();
    if (idx < 0 || idx >= g_count) return;
    memmove(&g_items[idx], &g_items[idx + 1], (size_t)(g_count - idx - 1) * sizeof(recent_item_t));
    g_count--;
    save_all();
}

void recents_clear(int cat) {
    ensure_loaded();
    int n = 0;
    for (int i = 0; i < g_count; ++i)
        if (cat != 0 && (int)g_items[i].cat != cat) g_items[n++] = g_items[i];
    g_count = n;
    if (cat == 0) g_clear_gen++;
    if (cat == 0 || cat == REC_VIDEO || cat == REC_BOOK) companion_places_clear();   /* what browsers told us too */
    save_all();
}

static void (*g_forget)(void);
void recents_on_forget(void (*fn)(void)) { g_forget = fn; }
void recents_forget(void) { recents_clear(0); if (g_forget) g_forget(); }

const recent_item_t *recents_list(int *out_count) {
    ensure_loaded();
    if (out_count) *out_count = g_count;
    return g_items;
}

void recents_fmt_when(time_t ts, char *buf, size_t cap) {
    if (!buf || !cap) return;
    time_t now = time(NULL);
    long diff = (long)(now - ts);
    if (diff < 60)        snprintf(buf, cap, "just now");
    else if (diff < 3600) snprintf(buf, cap, "%ldm ago", diff / 60);
    else if (diff < 86400) snprintf(buf, cap, "%ldh ago", diff / 3600);
    else if (diff < 172800) snprintf(buf, cap, "yesterday");
    else                  snprintf(buf, cap, "%ldd ago", diff / 86400);
}

static recents_done_fn g_done[REC_CAT_LAST + 1];
void recents_set_done(rec_cat_t cat, recents_done_fn fn) { if ((int)cat >= 0 && cat <= REC_CAT_LAST) g_done[cat] = fn; }
int  recents_done(const recent_item_t *it) { return it && (int)it->cat >= 0 && it->cat <= REC_CAT_LAST && g_done[it->cat] && g_done[it->cat](it); }

static recents_art_fn g_art[REC_CAT_LAST + 1];
void recents_set_art(rec_cat_t cat, recents_art_fn fn) {
    if ((int)cat >= 0 && cat <= REC_CAT_LAST) g_art[cat] = fn;
}
struct SDL_Texture *recents_art(struct SDL_Renderer *r, const recent_item_t *it) {
    if (!it || (int)it->cat < 0 || it->cat > REC_CAT_LAST || !g_art[it->cat]) return NULL;
    return g_art[it->cat](r, it);
}
