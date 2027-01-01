/* SPDX-License-Identifier: AGPL-3.0-only */
/* "Refresh" on the games shelf (games_refresh.h). The thread only looks at folders: the library stays as it is, and usable,
 * until the main thread reads it anew in one go. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_refresh.h"
#include "core/draw.h"
#include "core/job1.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/sfx.h"
#include "core/ui.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_library.h"
#include "domains/games/games_sysart.h"
#include "domains/games/games_wall.h"

#include <dirent.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define STEP_MS   90     /* a system stays at least that long in view */
#define WHOLE_MS  1100   /* and all of it: a blink would not say that anything happened */
#define STAY_MS   6000   /* the result */
#define DEEP      4
#define RING      24

typedef struct { char root[8][512]; int n; } look_t;
typedef unsigned long long hash_t;

static enum { IDLE, READING, RESULT } g_st;
static SDL_atomic_t g_seen[GAMES_CON_COUNT], g_stop;
static int     g_order[GAMES_CON_COUNT], g_n, g_at;   /* the systems on the shelf, and which one is shown */
static Uint32  g_t0, g_step;
static hash_t *g_was;
static int     g_nwas, g_new, g_gone, g_wait;   /* g_wait: not begun, the run that was stopped is still finishing its folder */

static void look(const char *dir, int depth) {
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && !SDL_AtomicGet(&g_stop) && (e = readdir(d)) != NULL) {
        char p[PATH_MAX];
        struct stat st;
        if (e->d_name[0] == '.' || snprintf(p, sizeof(p), "%s/%s", dir, e->d_name) >= (int)sizeof(p)) continue;
        if (stat(p, &st) == 0 && S_ISDIR(st.st_mode) && depth < DEEP) look(p, depth + 1);
    }
    if (d) closedir(d);
}

static void run(void *job) {
    const look_t *j = job;
    for (int i = 0; i < j->n; ++i) {
        DIR *d = opendir(j->root[i]);
        struct dirent *e;
        while (d && !SDL_AtomicGet(&g_stop) && (e = readdir(d)) != NULL) {
            char p[PATH_MAX];
            int con = e->d_name[0] == '.' ? -1 : games_sys_find(e->d_name);
            if (con < 0 || snprintf(p, sizeof(p), "%s/%s", j->root[i], e->d_name) >= (int)sizeof(p)) continue;
            look(p, 0);
            if (i == j->n - 1) SDL_AtomicSet(&g_seen[con], 1);   /* the other card may have some of it too */
        }
        if (d) closedir(d);
    }
}
static job1_t g_w = {.name = "games-refresh", .stack = 256 << 10, .size = sizeof(look_t), .run = run};

/* ---- what changed ---- */

static int cmp(const void *a, const void *b) { hash_t x = *(const hash_t *)a, y = *(const hash_t *)b; return x < y ? -1 : x > y; }

static hash_t *paths(int *count) {
    int n = 0, all = 0;
    for (int c = 0; c < GAMES_CON_COUNT; ++c) all += games_lib_rom_count(c);
    hash_t *v = malloc(((size_t)all + 1) * sizeof(*v));
    for (int c = 0; v && c < GAMES_CON_COUNT; ++c) {
        int k = 0;
        const game_rom_t *r = games_lib_roms(c, &k);
        for (int i = 0; i < k && n < all; ++i) {
            hash_t h = 1469598103934665603ull;
            for (const char *p = r[i].path; *p; ++p) h = (h ^ (unsigned char)*p) * 1099511628211ull;
            v[n++] = h;
        }
    }
    if (v) qsort(v, (size_t)n, sizeof(*v), cmp);
    *count = v ? n : 0;
    return v;
}

static void forget(void) { free(g_was); g_was = NULL; g_nwas = 0; }

/* ---- its course ---- */

static void begin(void) {
    look_t j = {.n = 0}, old;
    if (job1_inflight(&g_w, NULL)) return;
    job1_take(&g_w, &old);
    SDL_AtomicSet(&g_stop, 0);
    for (int c = 0; c < GAMES_CON_COUNT; ++c) SDL_AtomicSet(&g_seen[c], 0);
    for (; j.n < 8 && games_lib_root(j.n); ++j.n) snprintf(j.root[j.n], sizeof(j.root[0]), "%.511s", games_lib_root(j.n));
    if (job1_submit(&g_w, &j) != 0) return;
    g_wait = 0;
    forget();
    g_was = paths(&g_nwas);
    g_n = g_at = 0;
    for (int t = 0; t < games_wall_tab_count(); ++t) if (games_wall_tab_con(t) >= 0 && g_n < GAMES_CON_COUNT) g_order[g_n++] = games_wall_tab_con(t);
    g_t0 = g_step = SDL_GetTicks();
}

void games_refresh_start(void) {
    if (g_st == READING) return;
    g_st = READING;
    g_wait = 1;
    g_n = g_at = 0;
    begin();
}

int games_refresh_active(void) { return g_st != IDLE; }
int games_refresh_busy(void) { return g_st == READING; }

int games_refresh_tick(void) {
    Uint32 now = SDL_GetTicks();
    if (g_st == IDLE) return 0;
    motion_poke();
    if (g_st == RESULT) { if (now - g_t0 > STAY_MS) g_st = IDLE; return 0; }
    if (g_wait) begin();
    if (g_wait) return 0;
    int read = !job1_inflight(&g_w, NULL);
    if (g_at < g_n && now - g_step >= STEP_MS && (read || SDL_AtomicGet(&g_seen[g_order[g_at]]))) { ++g_at; g_step = now; }
    return read && g_at >= g_n && now - g_t0 >= WHOLE_MS;
}

static void compare(void) {
    int n = 0, a = 0, b = 0;
    hash_t *v = paths(&n);
    g_new = g_gone = 0;
    while (v && g_was && (a < g_nwas || b < n)) {
        if (b >= n || (a < g_nwas && g_was[a] < v[b])) { ++g_gone; ++a; }
        else if (a >= g_nwas || v[b] < g_was[a]) { ++g_new; ++b; }
        else { ++a; ++b; }
    }
    free(v);
    forget();
}

/* Y, Refresh: the same without the show. */
void games_refresh_now(app_ctx_t *ctx, void (*again)(void)) {
    char s[96];
    games_refresh_cancel();
    g_was = paths(&g_nwas);
    again();
    compare();
    g_st = RESULT;
    games_refresh_words(s, sizeof(s));
    g_st = IDLE;
    shell_toast(ctx, s, 0);
}

void games_refresh_done(void) {
    look_t j;
    job1_take(&g_w, &j);
    compare();
    g_st = RESULT;
    g_t0 = SDL_GetTicks();
    sfx_play(SFX_CONFIRM);
}

void games_refresh_cancel(void) { SDL_AtomicSet(&g_stop, 1); g_st = IDLE; forget(); }

void games_refresh_action(input_action_t act) {
    if (g_st == RESULT) g_st = IDLE;
    else if (act == ACT_BACK) games_refresh_cancel();
}

void games_refresh_shutdown(void) { games_refresh_cancel(); job1_stop(&g_w); }

/* ---- what is seen ---- */

const char *games_refresh_hint(void) { return g_st == READING ? "[B] Stop" : "[B] Close"; }

int games_refresh_state(int con) {
    for (int i = 0; i < g_n; ++i) if (g_order[i] == con) return i < g_at ? 2 : i == g_at;
    return 2;
}

void games_refresh_words(char *out, size_t cap) {
    int all = 0;
    for (int c = 0; g_st == RESULT && c < GAMES_CON_COUNT; ++c) all += games_wall_game_count(c);
    if (g_st == IDLE) snprintf(out, cap, "Looks for games you added or removed");
    else if (g_st == READING && g_at < g_n) snprintf(out, cap, "Reading %s", games_wall_label(g_order[g_at]));
    else if (g_st == READING) snprintf(out, cap, "Almost done");
    else if (!all) snprintf(out, cap, "No games found. Copy them to SD1/roms");
    else if (!g_new && !g_gone) snprintf(out, cap, "Nothing new, %d game%s in all", all, all == 1 ? "" : "s");
    else if (!g_gone) snprintf(out, cap, "%d new game%s, %d in all", g_new, g_new == 1 ? "" : "s", all);
    else if (!g_new) snprintf(out, cap, "%d game%s removed, %d in all", g_gone, g_gone == 1 ? "" : "s", all);
    else snprintf(out, cap, "%d new, %d removed, %d in all", g_new, g_gone, all);
}

/* Dots in a circle: a head runs round with a tail while it reads, all are lit when it is done. */
void games_refresh_ring(const dk_t *k, int cx, int cy, int rad, int dot, SDL_Color on, SDL_Color off, SDL_Color head) {
    int at = g_st == READING && motion_level() == 0 ? (int)((SDL_GetTicks() - g_t0) / 38 % RING) : -1;
    for (int i = 0; i < RING; ++i) {
        float a = (float)i / RING * 6.2831853f - 1.5707963f;
        int back = at < 0 ? RING : (at - i + RING) % RING, part = g_st == READING && at < 0 && g_n ? i * g_n < g_at * RING : g_st == RESULT;
        SDL_Color c = back == 0 ? head : back < 9 || part ? on : off;
        int d = back == 0 ? dot + 3 : back < 9 ? dot - back * dot / 18 : dot;
        draw_disc(k->r, cx + (int)lroundf(cosf(a) * (float)rad), cy + (int)lroundf(sinf(a) * (float)rad), d, c);
    }
}

void games_refresh_panel(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    const dk_t k = {r, app_font(ctx), th};
    const int w = 600, h = 430, x = (SCREEN_W - w) / 2, y = ui_content_top() + (ui_content_bot() - ui_content_top() - h) / 2, cx = SCREEN_W / 2, cy = y + 158;
    int px = ui_px(30), sp = ui_px(22), con = g_st == READING && g_at < g_n ? g_order[g_at] : WALL_TAB_REFRESH;
    char s[96];
    kb_veil(r, th, 0, KB_CONTENT_H, SCREEN_W, SCREEN_H - KB_CONTENT_H);   /* kb_panel() dims the rest: one even dark, down to the edge */
    kb_panel(r, th, x, y, w, h);
    games_refresh_ring(&k, cx, cy, 112, 12, th->accent, th->track, th->text);
    SDL_Rect q = {cx - 66, cy - 66, 132, 132};
    if (!games_sysart_draw(r, con, q)) games_icon_draw_box(r, games_icon_for_tab_con(con), 110, 70, cx - 55, cy - 35, th->text);
    font_draw_center(k.f, r, g_st == RESULT ? "Games refreshed" : "Refreshing games", cx, kb_ty(y + 326, px), px, FONT_BOLD, th->text);
    games_refresh_words(s, sizeof(s));
    font_draw_center(k.f, r, s, cx, kb_ty(y + 372, sp), sp, FONT_MEDIUM, g_st == RESULT ? th->text : th->muted);
}
