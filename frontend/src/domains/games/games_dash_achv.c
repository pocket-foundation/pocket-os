/* SPDX-License-Identifier: AGPL-3.0-only */
/* The unlocked achievements of all games, for Play Time (games_dash_achv.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_dash_achv.h"
#include "core/achv_account.h"
#include "core/fsx.h"
#include "core/kb.h"
#include "core/ui.h"
#include "domains/games/achv_data.h"
#include "domains/games/achv_list.h"
#include "domains/games/achv_pic.h"
#include "domains/games/games_library.h"
#include "domains/games/games_time.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ROWS 1000   /* the newest; the rest is in the list of each game */

typedef struct { char key[80], title[96]; int here; } from_t;   /* a game of which the card knows something */
typedef struct { unsigned id; int points, game; long long at; char badge[12], title[96]; } got_t;

static from_t *g_from;
static got_t  *g_v;
static int     g_nfrom, g_n, g_list;

void games_dash_achv_free(void) {
    if (games_dash_achv_shown()) achv_list_close();
    g_list = 0;
    free(g_from); free(g_v);
    g_from = NULL; g_v = NULL;
    g_nfrom = g_n = 0;
}

static int by_key(const void *a, const void *b) { return strcmp(((const from_t *)a)->key, ((const from_t *)b)->key); }

static int newest(const void *a, const void *b) {   /* the same moment: as the site numbers them */
    const got_t *x = a, *y = b;
    if (x->at != y->at) return x->at < y->at ? 1 : -1;
    return x->id < y->id ? -1 : x->id > y->id;
}

/* The files that are there; a big library has thousands of games and only a few of these. */
static void files(void) {
    char p[640];
    snprintf(p, sizeof(p), "%s/games", achv_dir());
    DIR *d = opendir(p);
    if (!d) return;
    int cap = 0;
    for (struct dirent *e; (e = readdir(d));) {
        size_t n = strlen(e->d_name);
        if (e->d_name[0] == '.' || n < 5 || n - 4 >= sizeof(g_from->key) || strcmp(e->d_name + n - 4, ".tsv")) continue;
        if (g_nfrom == cap) {
            from_t *w = realloc(g_from, (size_t)(cap += 64) * sizeof(*w));
            if (!w) break;
            g_from = w;
        }
        from_t *g = &g_from[g_nfrom++];
        memset(g, 0, sizeof(*g));
        memcpy(g->key, e->d_name, n - 4);
    }
    closedir(d);
    if (g_nfrom) qsort(g_from, (size_t)g_nfrom, sizeof(*g_from), by_key);
}

static void names(void) {   /* a file is named after the game's place on the card: ask every game for its own */
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        int n = 0;
        const game_rom_t *v = games_lib_roms(c, &n);
        for (int i = 0; v && i < n; ++i) {
            from_t k, *g;
            achv_key(games_lib_console(c)->folder, v[i].path, k.key, sizeof(k.key));
            if (!(g = bsearch(&k, g_from, (size_t)g_nfrom, sizeof(*g_from), by_key))) continue;
            str_copy(g->title, sizeof(g->title), v[i].title);
            g->here = 1;
        }
    }
}

int games_dash_achv_load(void) {
    int cap = 0, list = g_list;
    g_list = 0;   /* an open list has its own copy: it stays */
    games_dash_achv_free();
    g_list = list;
    if (!achv_acc().user[0]) return 0;
    files();
    if (!g_nfrom) return 0;
    names();
    for (int g = 0; g < g_nfrom; ++g) {
        achv_set_t s;
        int got = 0, all = 0;
        if (!achv_data_count(g_from[g].key, &got, &all) || got <= 0 || !achv_data_load(g_from[g].key, &s)) continue;
        for (int i = 0; i < s.n; ++i) {
            const achv_item_t *a = &s.v[i];
            if (!a->at) continue;
            if (g_n == cap) {
                got_t *w = realloc(g_v, (size_t)(cap += 128) * sizeof(*w));
                if (!w) break;
                g_v = w;
            }
            got_t *o = &g_v[g_n++];
            memset(o, 0, sizeof(*o));
            o->id = a->id; o->points = a->points; o->game = g; o->at = a->at;
            str_copy(o->badge, sizeof(o->badge), a->badge);
            str_copy(o->title, sizeof(o->title), a->title);
        }
        achv_data_free(&s);
    }
    if (g_n) qsort(g_v, (size_t)g_n, sizeof(*g_v), newest);
    if (g_n > MAX_ROWS) g_n = MAX_ROWS;
    for (int i = 0; i < g_n; ++i) achv_pic_want(g_v[i].badge);
    achv_pic_get();
    return g_n;
}

unsigned games_dash_achv_id(int i) { return i >= 0 && i < g_n ? g_v[i].id : 0; }

int games_dash_achv_at(unsigned id) {
    for (int i = 0; id && i < g_n; ++i) if (g_v[i].id == id) return i;
    return -1;
}

void games_dash_achv_open(int i) {
    if (i < 0 || i >= g_n) return;
    const from_t *g = &g_from[g_v[i].game];
    g_list = achv_list_open(g->key, g->here ? g->title : "Not on the card");
    if (g_list) { achv_list_show(g_v[i].id); achv_list_pictures(); }
}

int games_dash_achv_shown(void) { return g_list && achv_list_shown(); }

void games_dash_achv_empty(const char **head, const char **text) {
    int in = achv_acc().user[0] != 0;
    *head = in ? "Nothing unlocked yet" : "Not signed in";
    *text = in ? "What you unlock in any game is listed here." : "Settings, Games & apps, RetroAchievements.";
}

void games_dash_achv_row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, SDL_Rect b, int pic, int in, int i, int foc) {
    if (i < 0 || i >= g_n) return;
    const got_t *a = &g_v[i];
    const from_t *g = &g_from[a->game];
    int con = ui_console(), cy = b.y + b.h / 2, px = b.x + in, tx = px + pic + (con ? 18 : 16), rx = b.x + b.w - (con ? 24 : 20);
    int tp = con ? ui_px(26) : 18, sp = con ? ui_px(20) : 16, vp = sp, pair = tp + sp + (con ? 8 : 2);
    char day[32] = "", sub[160];
    SDL_Color mu = kb_row_muted(th, foc);
    achv_pic_draw(r, a->badge, 0, px, cy - pic / 2, pic, th->surface_2, th->muted);
    if (a->at > 1) games_day_text((time_t)a->at, day, sizeof(day));
    int end = rx - (day[0] ? font_draw_tnum_right(f, r, day, rx, kb_ty(cy, vp), vp, FONT_SEMIBOLD, mu) + 20 : 0);
    font_draw_ellipsis(f, r, a->title, tx, kb_ty(cy - pair / 2 + tp / 2, tp), end - tx, tp, FONT_SEMIBOLD, kb_row_fg(th, foc));
    snprintf(sub, sizeof(sub), "%s", g->here ? g->title : "Not on the card");
    font_draw_ellipsis(f, r, sub, tx, kb_ty(cy + pair / 2 - sp / 2, sp), end - tx, sp, FONT_MEDIUM, mu);
}
