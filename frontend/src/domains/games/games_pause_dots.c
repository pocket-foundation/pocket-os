/* SPDX-License-Identifier: AGPL-3.0-only */
/* The menu of a running game in the new look: the rows at the left, the stopped game in a tile at the right with the
 * music under it, and "Game options" as a page of its own. What a row does and says stays in games_pause.c and
 * games_pause_list.c. */
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_code.h"
#include "domains/games/games_ff.h"
#include "domains/games/games_pause.h"
#include "domains/games/games_pause_priv.h"
#include "domains/games/games_turbo.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_turbo.h"
#include "domains/media/media_session.h"
#include "core/clock.h"
#include "core/fun.h"
#include "core/kb_form.h"
#include "core/prefs.h"
#include "core/sys_hw.h"

#include <stdio.h>
#include <string.h>

/* ---- the stopped game ---- */

#define GW 564   /* its tile: the game keeps its shape, its first and last lines may give way */
#define GH 430
static SDL_Texture *g_stage;
static unsigned     g_key;

void gp_dots_release(void) { if (g_stage) SDL_DestroyTexture(g_stage); g_stage = NULL; g_key = 0; }

static void game(const dk_t *k, int x, int y) {
    SDL_Rect q = {x, y, GW, GH}, had, in = q;
    int on = SDL_RenderIsClipEnabled(k->r), h = GW * 3 / 4;
    if (on) SDL_RenderGetClipRect(k->r, &had);
    if (on && !SDL_IntersectRect(&q, &had, &in)) return;
    draw_rect(k->r, x, y, GW, GH, (SDL_Color){0x0C, 0x0C, 0x0D, 255});
    SDL_RenderSetClipRect(k->r, &in);
    retroarch_render(k->r, x, y + (GH - h) / 2, GW, h);
    SDL_RenderSetClipRect(k->r, on ? &had : NULL);
}

static unsigned stage_key(unsigned gen) {
    const ra_fx_cfg_t *fx = ra_fx_cfg();
    unsigned key = (gen * 2654435761u) ^ ((unsigned)fx->shader << 24) ^ ((unsigned)fx->aspect << 20) ^ ((unsigned)fx->bezel << 19);
    return key ? key : 1;
}

int gp_dots_stage_ok(unsigned gen) { return g_stage && g_key == stage_key(gen); }

/* Baked once: a press repaints the rows, not the scaled game. */
SDL_Texture *gp_dots_game(const dk_t *k, unsigned gen) {
    fun_target_t sv;
    if (gp_dots_stage_ok(gen)) return g_stage;
    gp_dots_release();
    if ((g_stage = fun_target_begin(k->r, GW, GH, k->th->bg, &sv)) == NULL) return NULL;
    game(k, 0, 0);
    fun_target_end(k->r, &sv);
    SDL_SetTextureBlendMode(g_stage, SDL_BLENDMODE_NONE);
    g_key = stage_key(gen);
    return g_stage;
}

void gp_dots_frame(app_ctx_t *ctx, SDL_Renderer *r, unsigned gen, int live) {
    dk_t k = gd_kit(ctx, r);
    SDL_Rect q = {454, 6, GW, GH};
    SDL_Texture *t = live ? NULL : gp_dots_game(&k, gen);
    draw_rect(r, 448, 0, SCREEN_W - 448, 442, k.th->bg);
    if (t) SDL_RenderCopy(r, t, NULL, &q); else game(&k, q.x, q.y);
    dots_round(r, q, DK_R, k.th->bg);
    gd_word(&k, live ? "Preview" : "Paused", q.x + 16, q.y + 16, 0);   /* the bezel has its words at the bottom */
}

/* ---- rows ---- */

static const char *pic_of(int row) {
    static const char *const p[MAIN_LEFT] = {"play", "save", "load", "repeat", "ff", "knobs", "swap", "back", "door"};
    return p[row];
}

static void menu(const dk_t *k, const char *con_tag, const char *title) {
    const gp_state_t *st = gp_state();
    int n = 0, i = 0, y = 22 + dk_title(k, title, 24, 20, 412, 50, 30, 2, k->th->text), cy = y + 22, y0 = cy + 24;
    gd_system(k, gd_con(con_tag), 25, cy, 412, 3, k->th->muted, k->th->muted, games_code());
    if (y0 < 132) y0 = 132;
    for (int row = 0; row < R_PAGE2; ++row) n += gp_row_on(row);
    int rh = (DK_BOT - 2 - y0) / (n > 0 ? n : 1);
    if (rh > 68) rh = 68;
    for (int row = 0; row < R_PAGE2; ++row) {
        if (!gp_row_on(row)) continue;
        SDL_Rect q = {12, y0 + i++ * rh, 430, rh - 6};
        int acc, foc = row == st->sel;
        if (st->confirm_row == row) {   /* the first A: the row is the red key */
            int px = ui_px(22);
            SDL_Color c = kb_armed_row(k->r, k->th, q.x, q.y, q.w, q.h, 0);
            gd_center(k, ui_ab(row == R_QUIT ? "Press A again to quit" : "Press A again to reset"), q.x + q.w / 2, q.y + q.h / 2, q.w - 24, px, FONT_SEMIBOLD, c);
            continue;
        }
        char v[48];
        gp_row_value(row, v, sizeof(v), &acc);
        dk_row_t w = {.label = gp_row_title(row), .value = v, .pic = pic_of(row), .go = gp_row_opens(row), .off = gp_row_dead(row)};
        dk_row(k, q, &w, foc, i == n);
    }
}

static const char *about(int row) {
    switch (row) {
    case R_AUDIO:   return "How loud the game is. Your music keeps its own level.";
    case R_DISPLAY: return ra_fx_has_res() ? "Picture, resolution and sound, for all games of this system." : "Picture, shape and sound, for all games of this system.";
    case R_CHEATS:  return "The spot before the first cheat is kept as a save state of its own.";
    case R_CORE:    return "The settings of the emulator itself.";
    case R_TURBO:   return "Buttons that repeat automatically. It ends with the game.";
    case R_ACHV:    return "What there is to unlock in this game.";
    default:        return "It gets a tick in Games and a place in Play Time.";
    }
}

static void options(const dk_t *k) {
    const gp_state_t *st = gp_state();
    int i = 0, n = 0, rh = ui_px(62), px = ui_px(18);
    dk_head(k, "Game options", NULL);
    for (int row = R_PAGE2; row < MAIN_LEFT; ++row) n += gp_row_on(row);
    if (n * rh > 540) rh = 540 / n;
    for (int row = R_PAGE2; row < MAIN_LEFT; ++row) {
        if (!gp_row_on(row)) continue;
        SDL_Rect q = {12, 80 + i++ * rh, 1000, rh - 6};
        int acc, foc = row == st->sel, cy = q.y + q.h / 2;
        char v[48];
        gp_row_value(row, v, sizeof(v), &acc);
        dk_row_t w = {.label = gp_row_title(row), .value = v, .go = gp_row_opens(row), .off = gp_row_dead(row)};
        dk_row(k, q, &w, foc, i == n);
        if (row != R_AUDIO) continue;
        int lit = (media_mixer_get()->game_vol + 2) / 5, vw = font_measure(k->f, "100%", px, FONT_MONO);
        gd_ink_t c = gd_ink(k, foc);
        dots_field(k->r, q.x + q.w - 18 - vw - 18 - 260, cy - 6, 20, 1, lit, 13, 0.76f, c.ink, c.off);
    }
    dk_text(k, about(st->sel), 30, 644, 960, 19, 1, FONT_MEDIUM, k->th->muted);
}

void gp_dots_list(app_ctx_t *ctx, SDL_Renderer *r, const char *con_tag, const char *title) {
    dk_t k = gd_kit(ctx, r);
    if (gp_nav_page()) { gd_page(&k); options(&k); return; }
    draw_rect(r, 0, 0, 448, DK_BOT, k.th->bg);
    menu(&k, con_tag, title);
}

/* The buttons, and the clock: a running game hides everything else that tells the time. */
void gp_dots_hints(app_ctx_t *ctx, SDL_Renderer *r, const char *hint) {
    char t[16], meta[32], h[200];
    int batt = -1, chg = 0;
    sys_hw_get_battery(&batt, &chg);
    clock_hm(t, sizeof(t), prefs_get()->time_24h);
    if (batt >= 0) snprintf(meta, sizeof(meta), "%s, %d%%", t, batt); else snprintf(meta, sizeof(meta), "%s", t);
    if (ra_turbo_on()) snprintf(h, sizeof(h), "%s  [%s] Stop Turbo", hint, games_turbo_key_name());
    else snprintf(h, sizeof(h), "%s", hint);
    gd_hints(ctx, r, h, meta);
}
