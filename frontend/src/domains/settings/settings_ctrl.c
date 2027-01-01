/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings > buttons and look, panels: routing and the shared Keybed row (settings_ctrl.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_dots.h"
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/ctrl_conf.h"
#include "domains/settings/settings_check.h"
#include "domains/settings/settings_screen.h"
#include "domains/settings/settings_sys.h"
#include "core/kb.h"
#include "core/kb_form.h"

#include <stdio.h>

static int g_open;
static int g_back;            /* calibrating came from "Check the controls": back there after it */
static int g_sum_ok;          /* row summaries cached until a panel closes */
static char g_sum[3][32];
static int  g_own[3];          /* not as it came */

void settings_ctrl_open(int which) {
    g_open = which;
    if (which == CTRL_STICKS) sticks_open();
    else if (which == CTRL_REMAP) remap_open();
    else if (which == CTRL_HOTKEYS) hotkeys_open();
    else if (which == CTRL_LIGHTS) lights_open();
    else if (which == CTRL_WALL) wallp_open();
    else if (which == CTRL_CHECK) check_open();
}

int settings_ctrl_is_open(void) { return g_open != CTRL_NONE; }

void settings_ctrl_on_action(app_ctx_t *ctx, input_action_t act) {
    int still = 0;
    if (g_open == CTRL_STICKS) still = sticks_on_action(ctx, act);
    else if (g_open == CTRL_REMAP) still = remap_on_action(ctx, act);
    else if (g_open == CTRL_HOTKEYS) still = hotkeys_on_action(ctx, act);
    else if (g_open == CTRL_LIGHTS) still = lights_on_action(ctx, act);
    else if (g_open == CTRL_WALL) still = wallp_on_action(ctx, act);
    else if (g_open == CTRL_CHECK) still = check_on_action(ctx, act);
    if (still) return;
    g_open = CTRL_NONE;
    g_sum_ok = 0;
    if (g_back) { g_back = 0; settings_ctrl_open(CTRL_CHECK); }
}

void settings_ctrl_tick(app_ctx_t *ctx, int visible) {
    if (g_open != CTRL_CHECK) return;
    int go = check_tick(ctx, visible);
    if (!go) return;
    g_open = CTRL_NONE;
    if (go == 2) { g_back = 1; settings_ctrl_open(CTRL_STICKS); }
}

int settings_ctrl_damage(app_ctx_t *ctx, SDL_Rect *out) { return g_open == CTRL_CHECK ? check_damage(ctx, out) : 0; }

void settings_ctrl_render(app_ctx_t *ctx, SDL_Renderer *r) {
    remap_tick(ctx);   /* the keep-or-revert countdown also runs out with no input */
    if (g_open == CTRL_STICKS) sticks_render(ctx, r);
    else if (g_open == CTRL_REMAP) remap_render(ctx, r);
    else if (g_open == CTRL_HOTKEYS) hotkeys_render(ctx, r);
    else if (g_open == CTRL_LIGHTS) lights_render(ctx, r);
    else if (g_open == CTRL_WALL) wallp_render(ctx, r);
    else if (g_open == CTRL_CHECK) check_render(ctx, r);
}

const char *settings_ctrl_hint(void) {
    if (g_open == CTRL_STICKS) return sticks_hint();
    if (g_open == CTRL_REMAP) return remap_hint();
    if (g_open == CTRL_HOTKEYS) return hotkeys_hint();
    if (g_open == CTRL_LIGHTS) return lights_hint();
    if (g_open == CTRL_WALL) return wallp_hint();
    if (g_open == CTRL_CHECK) return "";   /* its own line at the bottom */
    return NULL;
}

int settings_ctrl_animating(void) { return remap_counting(); }
/* The live stick view redraws at 30 fps (main_wait.c), not at the 60 fps of a busy loop. */
int settings_ctrl_frame_ms(void) { return g_open == CTRL_STICKS ? 33 : g_open == CTRL_CHECK ? check_frame_ms() : 0; }
int settings_controls_animating(void) { return settings_ctrl_animating() || settings_sys_animating(); }   /* + hold to reset */
void settings_controls_start(void) { ctrl_swap_move(); hotkeys_start(); }
int settings_home_is_hotkey(void) { return ctrl_home_is_hotkey(); }

static void summarise(void) {
    ctrl_remap_t m;
    ctrl_hotkeys_t h;
    ctrl_stick_t st[2], d;
    ctrl_remap_load(&m);
    ctrl_hotkeys_load(&h);
    ctrl_sticks_load(st);
    ctrl_stick_default(&d);
    int cal = 0, dz = st[0].dz != d.dz || st[1].dz != d.dz;
    for (int i = 0; i < 2; ++i)
        cal |= st[i].cx != d.cx || st[i].cy != d.cy || st[i].minx != d.minx || st[i].maxx != d.maxx ||
               st[i].miny != d.miny || st[i].maxy != d.maxy;
    g_own[CTRL_REMAP - 1] = !ctrl_remap_is_default(&m);
    g_own[CTRL_HOTKEYS - 1] = !ctrl_hotkeys_is_default(&h);
    g_own[CTRL_STICKS - 1] = cal || dz;
    snprintf(g_sum[CTRL_REMAP - 1], sizeof(g_sum[0]), "%s", !g_own[CTRL_REMAP - 1] ? "As printed"
             : (m.fn[CP_A] == CP_B && m.fn[CP_B] == CP_A) ? "A and B swapped" : "Your own");
    snprintf(g_sum[CTRL_HOTKEYS - 1], sizeof(g_sum[0]), "%s", g_own[CTRL_HOTKEYS - 1] ? "Your own" : "As they came");
    if (!cal && dz) snprintf(g_sum[CTRL_STICKS - 1], sizeof(g_sum[0]), "Deadzone %d %%", (st[0].dz * 100 + 1024) / 2048);
    else snprintf(g_sum[CTRL_STICKS - 1], sizeof(g_sum[0]), "%s", cal ? "Calibrated" : "As they came");
    g_sum_ok = 1;
}

const char *settings_ctrl_summary(int which) {
    if (which < CTRL_STICKS || which > CTRL_HOTKEYS) return "";
    if (!g_sum_ok) summarise();
    return g_sum[which - 1];
}

int settings_ctrl_changed(int which) {
    if (which < CTRL_STICKS || which > CTRL_HOTKEYS) return 0;
    if (!g_sum_ok) summarise();
    return g_own[which - 1];
}

int settings_plain_bg(void) { return settings_wallpaper_open() || g_open == CTRL_CHECK; }

/* These are a whole screen, not a panel over the rows. */
const char *settings_ctrl_crumb(void) { return g_open == CTRL_WALL ? "Wallpaper" : g_open == CTRL_CHECK ? "Check the controls" : NULL; }

/* ---------------- shared drawing ---------------- */

void ctrl_panel(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *note) {
    if (ui_dots()) { settings_dots_page(ctx, r, title, note); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int tp = pn_title_px(), np = pn_sub_px(), cy = PNL_Y + (ui_console() ? 50 : 44);
    kb_panel(r, th, PNL_X, PNL_Y, PNL_W, PNL_H);
    int nw = note ? font_measure(f, note, np, FONT_MEDIUM) : 0;
    font_draw_ellipsis(f, r, title, PNL_X + 28, kb_ty(cy, tp), PNL_W - 56 - (nw ? nw + 24 : 0), tp, FONT_SEMIBOLD, th->text);
    if (note) font_draw_right(f, r, note, PNL_X + PNL_W - 28, kb_ty(cy, np), np, FONT_MEDIUM, th->muted);
}

void ctrl_row(app_ctx_t *ctx, SDL_Renderer *r, int slot, const ctrl_row_t *row, int focused) {
    ctrl_row_at(ctx, r, PNL_LIST_Y + slot * PNL_PITCH, row, focused);
}

static void arrow(SDL_Renderer *r, float tip, float cy, int a, int left, SDL_Color c) {
    float b = left ? tip + a + 2 : tip - a - 2;
    draw_tri(r, b, cy - a, b, cy + a, tip, cy, c);
}

static void arrow_at(SDL_Renderer *r, int tip, int cy, int a, int left, SDL_Color c) {
    if (ui_dots()) settings_dots_arrow(r, left ? tip - 4 : tip, cy, left ? -1 : 1, c);
    else arrow(r, (float)tip, (float)cy, a, left, c);
}

/* Console: surface row, inverse fill when focused, 84 px (text size scales it). */
void ctrl_row_at(app_ctx_t *ctx, SDL_Renderer *r, int y, const ctrl_row_t *row, int focused) {
    ctrl_row_h(ctx, r, y, PNL_ROW_H, row, focused);
}

void ctrl_row_h(app_ctx_t *ctx, SDL_Renderer *r, int y, int h, const ctrl_row_t *row, int focused) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), dots = ui_dots(), pad = dots ? 18 : con ? 24 : 20;
    int x = PNL_X + 12, w = PNL_W - 24, cy = y + h / 2;
    int rx = x + w - pad, vp = pn_value_px(), a = pn_arrow(vp);
    if (dots) settings_dots_plate(r, th, x, y, w, h, focused);
    else kb_list_row(r, th, x, y, w, h, focused);
    int inv = kb_row_focused(focused);
    SDL_Color fg = kb_row_fg(th, focused), mu = kb_row_muted(th, focused);
    SDL_Color ink = row->danger && !inv ? th->danger_ink : fg;
    int vw = 0;
    if (row->kind == 1 && dots) vw = rx - settings_dots_switch(ctx, r, 0, row->toggle_on, rx, cy, focused);
    else if (row->kind == 1) {
        int tw = kb_toggle_w(), thh = kb_toggle_h();
        kb_toggle(r, th, rx - tw, cy - thh / 2, row->toggle_on);
        vw = tw + font_draw_right(f, r, row->toggle_on ? "On" : "Off", rx - tw - 14,
                                  kb_ty(cy, con ? vp : 18), con ? vp : 18, FONT_MEDIUM, fg) + 14;
    } else if (row->kind == 2) {
        arrow_at(r, rx, cy, a, 0, ink);
        vw = 2 * a + 10;
        if (row->value) vw += font_draw_right(f, r, row->value, rx - vw, kb_ty(cy, vp), vp, FONT_MEDIUM, con && !inv ? mu : ink);
    } else if (row->value) {   /* kind 0: value with arrows when focused; kind 3: read-only text */
        int ax = rx, arrows = focused && row->kind == 0;
        if (arrows) { arrow_at(r, ax, cy, a, 0, ink); ax -= 2 * a + 10; }
        int tw = font_draw_right(f, r, row->value, ax, kb_ty(cy, vp), vp, FONT_MEDIUM, con && !inv && !row->danger ? mu : ink);
        if (arrows) arrow_at(r, ax - tw - a - 8, cy, a, 1, ink);
        vw = (rx - ax) + tw + (arrows ? 2 * a + 10 : 0);
    }
    int lp = pn_label_px(), sp = pn_sub_px();
    int tw = w - 40 - vw - 24;
    int two = row->sub && row->sub[0];
    int ly = two ? cy - (con ? sp * 6 / 10 + 2 : 12) : cy, sy = cy + (con ? lp * 6 / 10 + 2 : 14);
    font_draw_ellipsis(f, r, row->label, x + pad, kb_ty(ly, lp), tw, lp, FONT_SEMIBOLD, fg);
    if (two) font_draw_ellipsis(f, r, row->sub, x + pad, kb_ty(sy, sp), tw, sp, FONT_MEDIUM, mu);
}

void ctrl_footer(app_ctx_t *ctx, SDL_Renderer *r, const char *text, int danger) {
    if (!text || !text[0]) return;
    const theme_t *th = app_theme(ctx);
    int bp = pn_body_px();
    font_draw_wrapped(app_font(ctx), r, text, PNL_X + 32, PNL_LIST_Y + PNL_ROWS * PNL_PITCH + 6, PNL_W - 64, bp, pn_line(bp) - (ui_console() ? 0 : 2),
                      FONT_MEDIUM, danger ? th->danger_ink : th->muted);
}
