/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pause drawer layout per look and the few helpers both looks share
 * (docs/ux/console-ui.md; console ui = the mock's "pause" screen). */
#include "domains/games/games_pause_priv.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/games_pause.h"
#include "domains/games/games_turbo.h"
#include "domains/games/retroarch_turbo.h"
#include "domains/media/media_session.h"
#include "core/clock.h"
#include "core/fun.h"
#include "core/icons.h"
#include "core/sprite.h"
#include "core/kb_form.h"
#include "core/prefs.h"
#include "core/sys_hw.h"

#include <stdint.h>
#include <stdio.h>

gp_lay_t gp_lay(void) {
    const ui_metrics_t *m = ui_m();
    if (!m->console) return (gp_lay_t){0, 32, 408, 84, 692, 56, 6, 18, 16, 16, 10};
    return (gp_lay_t){1, 28, 464, 104, SCREEN_H - HINTBAR_H - 12, m->row_h_sm, m->row_gap, m->primary_px,
                      m->secondary_px, m->meta_px, 14};
}

void gp_header(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *badge, SDL_Color bc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    gp_lay_t L = gp_lay();
    int cy = L.console ? 54 : 42, tp = L.console ? ui_m()->heading_px : 24;
    icon_chevron_left(r, L.x + 8, cy, L.console ? 18 : 14, th->esc_ink);
    int tx = L.x + (L.console ? 36 : 28);
    font_draw_ellipsis(f, r, title, tx, kb_ty(cy, tp), L.w - (tx - L.x) - 120, tp, FONT_SEMIBOLD, th->text);
    if (badge && badge[0]) font_draw_right(f, r, badge, L.x + L.w, kb_ty(cy, L.px3), L.px3, FONT_MEDIUM, bc);
}

void gp_stepper(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h, const char *val, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    gp_lay_t L = gp_lay();
    int inv = kb_row_focused(foc), px = L.console ? L.px2 : 16;
    SDL_Color fg = inv ? th->inv_fg : th->text, ch = inv ? th->inv_fg : (foc ? th->text : th->muted);
    SDL_Color box = th->track;
    if (inv) {   /* on the focus plate: a tone of it (1/8 of its ink), never a ring */
        SDL_Color p = th->inv_fill, i = th->inv_fg;
        box = (SDL_Color){(Uint8)((p.r * 7 + i.r) / 8), (Uint8)((p.g * 7 + i.g) / 8), (Uint8)((p.b * 7 + i.b) / 8), 255};
    }
    draw_rrect(r, x, y, w, h, L.console ? h / 2 : 10, box);
    icon_chevron_left(r, x + 16, y + h / 2, L.console ? 12 : 10, ch);
    icon_chevron_right(r, x + w - 16, y + h / 2, L.console ? 12 : 10, ch);
    int max_w = w - 56, ty = kb_ty(y + h / 2, px);
    if (font_measure(f, val, px, FONT_MEDIUM) <= max_w) font_draw_center(f, r, val, x + w / 2, ty, px, FONT_MEDIUM, fg);
    else font_draw_ellipsis(f, r, val, x + 28, ty, max_w, px, FONT_MEDIUM, fg);
}

/* Stage: the paused game, 4:3, no frame; the drawer on the left.
 * The stage right of the drawer (x >= SX: backdrop, the scaled game) does not change while the drawer is open: it is baked into
 * one opaque texture per open (and per theme / look / picture / shape) and
 * copied per frame, so a focus move repaints the drawer, not the scaled
 * game. The display sub-view draws it live (its preview follows the steppers). */
static SDL_Texture *g_stage;
static unsigned     g_stage_gen = 1, g_stage_key;

void gp_stage_dirty(void) { ++g_stage_gen; }
void games_pause_release(void) { gp_dots_release(); if (g_stage) SDL_DestroyTexture(g_stage); g_stage = NULL; g_stage_key = 0; }

static void stage(SDL_Renderer *r, const theme_t *th, int con, int ox, int bot) {
    int fx = (con ? 548 : 476) - ox, fw = con ? 448 : 532, fh = fw * 3 / 4, fy = con ? 40 : 36;
    draw_rect(r, 0, 0, SCREEN_W - ox, bot, th->display_bg);
    retroarch_render(r, fx, fy, fw, fh);
}

static unsigned stage_key(const theme_t *th, int con) {
    const ra_fx_cfg_t *fx = ra_fx_cfg();
    unsigned key = (g_stage_gen * 2654435761u) ^ (unsigned)(uintptr_t)th ^ ((unsigned)con << 30) ^
                   ((unsigned)fx->shader << 24) ^ ((unsigned)fx->aspect << 20) ^ ((unsigned)fx->bezel << 19);
    return key ? key : 1;
}

unsigned gp_stage_gen(void) { return g_stage_gen; }
int gp_stage_ok(app_ctx_t *ctx) { return ui_dots() ? gp_dots_stage_ok(g_stage_gen) : g_stage && g_stage_key == stage_key(app_theme(ctx), ui_m()->console); }
SDL_Rect gp_drawer_rect(void) { return ui_dots() ? (SDL_Rect){0, 0, 448, SCREEN_H - HINTBAR_H} : (SDL_Rect){0, 0, ui_m()->console ? 518 : 464, SCREEN_H - HINTBAR_H}; }

/* Clock and battery over the picture's right end: a running game hides the top bar. */
SDL_Rect gp_status_rect(void) { return ui_dots() ? (SDL_Rect){0, SCREEN_H - HINTBAR_H, SCREEN_W, HINTBAR_H} : ui_m()->console ? (SDL_Rect){548, 0, 448, 40} : (SDL_Rect){476, 0, 532, 36}; }

unsigned gp_status_sig(void) {
    int batt = -1, chg = 0;
    sys_hw_get_battery(&batt, &chg);
    return (unsigned)(clock_now() / 60) * 1024u + (unsigned)(batt + 1) * 4u + (chg ? 2u : 0u) + (prefs_get()->time_24h ? 1u : 0u) + (ra_turbo_on() ? 1u << 31 : 0u);
}

static void status(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    SDL_Rect b = gp_status_rect();
    int px = ui_m()->band_status_px, cy = b.y + b.h / 2, rx = b.x + b.w, batt = -1, chg = 0;
    char t[16];
    sys_hw_get_battery(&batt, &chg);
    if (batt >= 0) {
        kb_battery(r, th, rx - KB_BATTERY_W, cy - KB_BATTERY_H / 2, batt, chg, th->display_bg);
        rx -= KB_BATTERY_W + 10;
        snprintf(t, sizeof(t), "%d%%", batt);
        rx -= font_draw_tnum_right(f, r, t, rx, kb_ty(cy, px), px, FONT_MEDIUM, th->display_ink) + 20;
    }
    clock_hm(t, sizeof(t), prefs_get()->time_24h);
    font_draw_tnum_right(f, r, t, rx, kb_ty(cy, px), px, FONT_SEMIBOLD, th->display_ink);
    if (ra_turbo_on()) {   /* over the picture's left end, only while it is on */
        const char *k = games_turbo_key_name();   /* a smaller key than the hint bar's: this strip is 40 px */
        int kw = font_measure(f, k, 18, FONT_SEMIBOLD) + 20;
        draw_rrect(r, b.x, cy - 14, kw, 28, 8, th->control);
        font_draw(f, r, k, b.x + 10, kb_ty(cy, 18), 18, FONT_SEMIBOLD, th->display_ink);
        font_draw(f, r, "Stop turbo", b.x + kw + 10, kb_ty(cy, 20), 20, FONT_MEDIUM, th->display_ink);
    }
}

void gp_frame(app_ctx_t *ctx, SDL_Renderer *r, int live) {
    if (ui_dots()) { gp_dots_frame(ctx, r, g_stage_gen, live); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int bot = SCREEN_H - HINTBAR_H, con = m->console, sx = con ? 518 : 464;
    unsigned key = stage_key(th, con);
    if (!live && (!g_stage || g_stage_key != key)) {
        games_pause_release();
        fun_target_t sv;
        g_stage = fun_target_begin(r, SCREEN_W - sx, bot, th->display_bg, &sv);
        if (g_stage) {
            stage(r, th, con, sx, bot);
            fun_target_end(r, &sv);
            SDL_SetTextureBlendMode(g_stage, SDL_BLENDMODE_NONE);
            g_stage_key = key;
        }
    }
    SDL_Rect sd = {sx, 0, SCREEN_W - sx, bot};
    if (!live && g_stage) SDL_RenderCopy(r, g_stage, NULL, &sd);
    else {
        SDL_Rect vp;
        SDL_RenderGetViewport(r, &vp);
        SDL_RenderSetViewport(r, &sd);
        stage(r, th, con, sx, bot);   /* drawn in place: the viewport origin is sx */
        SDL_RenderSetViewport(r, &vp);
        g_stage_key = 0;             /* the preview moved on: bake again when it is still */
    }
    status(ctx, r);
    if (live) {
        int px = m->meta_px, fx0 = con ? 548 : 476, ly = (con ? 40 : 36) + (con ? 448 : 532) * 3 / 4 + 30;
        kb_marker(r, fx0, ly - px / 2 - 2, px - 2, th->display_yellow);
        font_draw(f, r, "Live preview", fx0 + px + 8, kb_ty(ly, px), px, FONT_MEDIUM, th->display_ink);
    }
    /* the drawer: only its own area is filled, never the whole screen */
    if (con) draw_rect(r, 0, 0, sx, bot, th->bg);
    else { draw_rect(r, 0, 0, sx, bot, th->display_bg); kb_panel_box(r, th, 12, 8, 448, 692); }
}

SDL_Rect gp_card_rect(void) {
    if (ui_dots()) return (SDL_Rect){448, 442, SCREEN_W - 448, SCREEN_H - HINTBAR_H - 442};
    int con = ui_m()->console, y = con ? 392 : 451;
    return con ? (SDL_Rect){548, y, 448, 680 - y} : (SDL_Rect){476, y, 532, 700 - y};
}

void gp_card_draw(app_ctx_t *ctx, SDL_Renderer *r, int list_open) { if (ui_dots()) gp_dots_card(ctx, r, list_open); else media_card_draw(ctx, r, gp_card_rect(), list_open); }

static SDL_Rect help_box(void) {
    int con = ui_m()->console, fx = con ? 548 : 476, fw = con ? 448 : 532, fy = (con ? 40 : 36) + fw * 3 / 4;
    return (SDL_Rect){fx, fy + 64, fw, SCREEN_H - HINTBAR_H - (fy + 64)};
}

void gp_help(app_ctx_t *ctx, SDL_Renderer *r, const char *help) {
    SDL_Rect b = help_box();
    int px = ui_value_px();
    font_draw_wrapped(app_font(ctx), r, help, b.x, b.y, b.w, px, px + 10, FONT_REGULAR, app_theme(ctx)->display_ink);
}
