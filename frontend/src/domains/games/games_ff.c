/* SPDX-License-Identifier: AGPL-3.0-only */
/* Fast forward: speed, left on or not, and the mark in the game (games_ff.h). */
#include "domains/games/games_ff.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_mark_dots.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_perf.h"
#include "core/draw.h"
#include "core/prefs.h"
#include "core/ui.h"

#include <math.h>
#include <stdio.h>

static int g_on;      /* left on from the pause menu */
static int g_shown;   /* tenths of the speed on the mark (30 = 3x), 0 = no mark */

int games_ff_speed(void) { return prefs_get()->game_ff_speed; }

void games_ff_step(int dir) {
    int v = games_ff_speed() + (dir > 0 ? 1 : -1);
    if (v < FF_MIN || v > FF_MAX) return;
    sys_prefs_t p = *prefs_get();
    p.game_ff_speed = v;
    sys_hw_prefs_save(&p);
}

int games_ff_on(void) { return g_on; }

void games_ff_set_on(app_ctx_t *ctx, int on) {
    g_on = on;
    if (!ctx) return;
    shell_toast(ctx, on ? "To stop fast forward, press MENU + Right" : "Fast forward off", 0);   /* the speed is in the mark */
}

/* The row in the pause menu: what was asked for, and what the game reached when it cannot do that. */
static int g_had;     /* the mark when the game was last seen running */
void games_ff_value(char *out, size_t cap) {
    int want = games_ff_speed();
    if (!g_on) snprintf(out, cap, "%dx", want);
    else if (!g_had || g_had >= want * 10) snprintf(out, cap, "On \xC2\xB7 %dx", want);
    else if (g_had % 10) snprintf(out, cap, "Up to %dx, now %d.%dx", want, g_had / 10, g_had % 10);
    else snprintf(out, cap, "Up to %dx, now %dx", want, g_had / 10);
}

/* What the mark says: a game that cannot reach the chosen speed shows the one it has. */
static int shown_speed(void) {
    int want = games_ff_speed() * 10;
    double real = ra_perf_ff() * 10;   /* 0 = not measured yet */
    if (real <= 0) return want;
    int s = real >= want * 0.9 ? want : (int)lround(real / 5) * 5;
    if (s < 10) s = 10;
    int steady = g_shown && g_shown <= want && fabs(real - g_shown) < 4 && real < want * 0.97;
    return steady ? g_shown : s;       /* no flicker between two neighbours */
}

void games_ff_frame(int hold, int run) {
    int go = run && (hold || g_on);
    ra_fx_cfg()->ff_mult = go ? games_ff_speed() : 1;
    g_shown = go ? shown_speed() : 0;
    if (go) g_had = ra_perf_ff() > 0 ? g_shown : 0;
    else if (run) g_had = 0;
}

static int g_layer;
void games_ff_mark_layer(int on) { g_layer = on; }
int games_ff_mark_value(void) { return g_shown; }
int games_ff_mark_shown(void) { return g_shown && !g_layer; }
int games_ff_mark_changed(void) {
    static int last;
    int now = g_layer ? 0 : g_shown, ch = now != last;
    last = now;
    return ch;
}

/* The mark: two chevrons and the speed in the pixel face of the system badges, so
 * the fast path (plain memory, no fonts) and the normal one draw the same thing. */
#define MK_H 40
#define MK_Y 20
#define MK_S 3                 /* screen pixels per font pixel: digits 21 px tall */
#define MK_TX 48               /* the text starts here */
static const unsigned char K_X[7]   = {0, 0, 0x11, 0x0A, 0x04, 0x0A, 0x11};
static const unsigned char K_DOT[7] = {0, 0, 0, 0, 0, 0, 0x10};

typedef struct { const unsigned char *g[4]; int x[4], n, w; } mark_t;

static void mark_add(mark_t *m, const unsigned char *g, int cols) {
    m->g[m->n] = g; m->x[m->n++] = m->w;
    m->w += (cols + 1) * MK_S;
}

static mark_t mark_lay(void) {
    mark_t m = {.w = MK_TX};
    mark_add(&m, games_icon_glyph((char)('0' + g_shown / 10)), 5);
    if (g_shown % 10) { mark_add(&m, K_DOT, 1); mark_add(&m, games_icon_glyph((char)('0' + g_shown % 10)), 5); }
    mark_add(&m, K_X, 5);
    m.w += 12 - MK_S;
    return m;
}

/* The new look: a light plate at the top left, two chevrons and the speed. */
static gmark_t g_dots;
static const gmark_t *dots(void) {
    static const unsigned char chev[9] = {0x10, 0x18, 0x1C, 0x1E, 0x1F, 0x1E, 0x1C, 0x18, 0x10};
    if (g_dots.px && g_dots.key == (unsigned)g_shown) return &g_dots;
    char s[16];
    if (g_shown % 10) snprintf(s, sizeof(s), "%d.%d*", g_shown / 10, g_shown % 10);
    else snprintf(s, sizeof(s), "%d*", g_shown / 10);
    int x = 16 + 11 * GMK_P + 12;
    gmk_begin(&g_dots, gmk_word(NULL, s, x, GMK_ON) - GMK_P + 16, GMK_CREAM);
    gmk_rows(&g_dots, chev, 5, 9, 16, GMK_ON);
    gmk_rows(&g_dots, chev, 5, 9, 16 + 6 * GMK_P, GMK_ON);
    gmk_word(&g_dots, s, x, GMK_ON);
    g_dots.key = (unsigned)g_shown;
    return &g_dots;
}

int games_ff_mark_w(void) { return g_shown && !ui_dots() ? mark_lay().w : 0; }   /* what turbo's mark has to leave free */

void games_ff_mark(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!g_shown) return;
    if (ui_dots()) { dots(); gmk_show(&g_dots, r, GMK_X); return; }
    const theme_t *th = app_theme(ctx);
    mark_t m = mark_lay();
    int x0 = SCREEN_W - 20 - m.w, ty = MK_Y + (MK_H - 7 * MK_S) / 2;
    draw_rrect(r, x0, MK_Y, m.w, MK_H, 10, th->display_bg);
    for (int i = 0; i < 2; ++i) {
        float x = (float)(x0 + 12 + i * 14);
        draw_tri(r, x, MK_Y + 11.0f, x, MK_Y + MK_H - 11.0f, x + 13.0f, MK_Y + MK_H / 2.0f, th->play);
    }
    for (int k = 0; k < m.n; ++k)
        for (int c = 0; c < 35; ++c)
            if (m.g[k][c / 5] >> (4 - c % 5) & 1) draw_rect(r, x0 + m.x[k] + c % 5 * MK_S, ty + c / 5 * MK_S, MK_S, MK_S, th->play);
}

static uint32_t argb(SDL_Color c) { return 0xFF000000u | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b; }

void games_ff_mark_direct(void *mem, int stride, int w, int h) {
    if (!games_ff_mark_shown() || !mem || w < SCREEN_W || h < MK_Y + MK_H) return;
    if (ui_dots()) { gmk_copy(dots(), mem, stride, GMK_X); return; }
    int ti = prefs_get()->theme_idx % THEME_COUNT, ty = (MK_H - 7 * MK_S) / 2;
    const theme_t *th = ui_console() ? theme_console(ti) : &THEMES[ti];
    uint32_t bg = argb(th->display_bg), fg = argb(th->play);
    mark_t m = mark_lay();
    for (int y = 0; y < MK_H; ++y) {
        uint32_t *row = (uint32_t *)(void *)((unsigned char *)mem + (size_t)(MK_Y + y) * (size_t)stride) + (SCREEN_W - 20 - m.w);
        int dy = y < MK_H / 2 ? y - 11 : MK_H - 11 - y, gy = y - ty;   /* chevron width grows to the middle */
        for (int x = 0; x < m.w; ++x) row[x] = bg;
        for (int i = 0; i < 2 && dy >= 0; ++i)
            for (int x = 0; x <= dy * 13 / 9; ++x) row[12 + i * 14 + x] = fg;
        for (int k = 0; k < m.n && gy >= 0 && gy < 7 * MK_S; ++k)
            for (int x = 0; x < 5 * MK_S; ++x)
                if (m.g[k][gy / MK_S] >> (4 - x / MK_S) & 1) row[m.x[k] + x] = fg;
    }
}
