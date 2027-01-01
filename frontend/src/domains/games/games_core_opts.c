/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pause drawer › core options: the emulator's own settings (games_core_opts.h).
 *
 * One row per option: its name over a stepper. An option that is not at its
 * default says "changed" beside its name; the text under the game picture has the
 * full name and the default of the focused one. X puts that option back. "reset
 * all" stands under the list and never scrolls away; Y goes straight to it, and
 * it always asks once more. */
#include "domains/games/games_core_opts.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_pause_priv.h"
#include "domains/games/games_ui.h"
#include "domains/games/retroarch.h"
#include "core/ui.h"
#include "core/draw.h"
#include "core/empty_state.h"

#include <stdio.h>

static int g_sel, g_scroll, g_last = -1;   /* g_sel == option count: the "reset all" row */
static int g_armed, g_back;                /* reset all asks once more; the row B goes back to */
static kb_slide_t g_slide;

void games_core_opts_open(void) { g_sel = g_scroll = g_armed = g_back = 0; g_last = -1; kb_slide_jump(&g_slide); }

static int changed(int i) { const ra_core_opt_t *o = retroarch_opt_get(i); return o && o->cur != o->def; }

int gp_opts_changed(void) {
    int n = 0;
    for (int i = 0; i < retroarch_opt_count(); ++i) n += changed(i);
    return n;
}

typedef struct { int y0, rh, pitch, vis, foot_y, foot_h; } ol_t;

static ol_t lay(void) {
    if (ui_dots()) {   /* full lines, "reset all" under them */
        int h = ui_px(62), n = (560 - 80) / h;
        return (ol_t){.y0 = 80, .rh = h - 6, .pitch = h, .vis = n, .foot_y = 80 + n * h, .foot_h = h - 6};
    }
    gp_lay_t L = gp_lay();
    ol_t o = {.y0 = L.top, .rh = L.console ? L.px3 + 64 : 62, .foot_h = L.console ? ui_px(60) : 52};
    int gap = L.console ? 10 : 6;
    o.pitch = o.rh + gap;
    o.foot_y = L.bot - o.foot_h - (L.console ? 0 : 4);
    o.vis = ui_rows_fit(o.foot_y - 12 - o.y0, o.rh, gap);
    return o;
}

static void follow(int cnt, int vis) {
    if (g_sel > cnt) g_sel = cnt;
    if (g_sel < cnt) ui_scroll_follow(&g_scroll, g_sel, vis, cnt);   /* on "reset all" the list stays where it is */
}

static void put_back(int i) {
    const ra_core_opt_t *o = retroarch_opt_get(i);
    if (o) retroarch_opt_step(i, o->def - o->cur);
}

int games_core_opts_on_action(app_ctx_t *ctx, input_action_t act) {
    int cnt = retroarch_opt_count(), n = gp_opts_changed();
    if (g_armed) {   /* A resets, anything else keeps */
        g_armed = 0;
        if (act == ACT_CONFIRM) {
            retroarch_opt_reset_defaults();
            shell_toast(ctx, n == 1 ? "1 option is back to its default" : "All options are back to their defaults", 0);
            g_sel = g_back;
            return 0;
        }
        if (act == ACT_BACK || act == ACT_SEC) { g_sel = g_back; return 0; }
    }
    if (act == ACT_BACK) return 1;
    if (cnt <= 0) return 0;
    int total = cnt + 1, vis = lay().vis;
    switch (act) {
    case ACT_UP:   g_sel = (g_sel + total - 1) % total; break;
    case ACT_DOWN: g_sel = (g_sel + 1) % total; break;
    case ACT_L2:   g_sel = g_sel > vis ? g_sel - vis : 0; break;
    case ACT_R2:   if (g_sel < cnt) g_sel = g_sel + vis < cnt ? g_sel + vis : cnt - 1; break;
    case ACT_LEFT: case ACT_RIGHT:
        if (g_sel < cnt) retroarch_opt_step(g_sel, act == ACT_LEFT ? -1 : +1);
        break;
    case ACT_CTX:  if (g_sel < cnt && changed(g_sel)) put_back(g_sel); break;
    case ACT_SEC:
        if (n) { g_back = g_sel < cnt ? g_sel : 0; g_sel = cnt; g_armed = 1; }
        break;
    case ACT_CONFIRM:
        if (g_sel < cnt) retroarch_opt_step(g_sel, +1);
        else if (n) { g_back = cnt; g_armed = 1; }
        break;
    default: break;
    }
    return 0;
}

/* Name (and "changed") over the value. */
static void draw_option(app_ctx_t *ctx, SDL_Renderer *r, const ol_t *o, int i, int y) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    gp_lay_t L = gp_lay();
    const ra_core_opt_t *op = retroarch_opt_get(i);
    int foc = i == g_sel, px = L.px3, sh = L.console ? 44 : 30, right = L.x + L.w - 16;
    if (changed(i)) {
        SDL_Color c = kb_row_focused(foc) ? kb_row_fg(th, foc) : th->accent_ink;
        right -= font_measure(f, "Changed", px, FONT_SEMIBOLD);
        font_draw(f, r, "Changed", right, y + 6, px, FONT_SEMIBOLD, c);
        right -= 12;
    }
    font_draw_ellipsis(f, r, op->label, L.x + 16, y + 6, right - L.x - 16, px, FONT_MEDIUM, kb_row_muted(th, foc));
    gp_stepper(ctx, r, L.x + 12, y + o->rh - sh - 6, L.w - 24, sh, op->vals[op->cur], foc);
}

static void draw_foot(app_ctx_t *ctx, SDL_Renderer *r, const ol_t *o, int foc, int n) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    gp_lay_t L = gp_lay();
    int cy = o->foot_y + o->foot_h / 2, px = L.console ? L.px2 : 18;
    char m[48];
    if (g_armed) {
        SDL_Color lg = kb_armed_row(r, th, L.x, o->foot_y, L.w, o->foot_h, foc);
        snprintf(m, sizeof(m), "%s %d option%s", ui_ab("Press A to reset"), n, n == 1 ? "" : "s");
        font_draw_center(f, r, m, L.x + L.w / 2, kb_ty(cy, px), px, FONT_SEMIBOLD, lg);
        return;
    }
    snprintf(m, sizeof(m), n ? "%d changed" : "Nothing changed", n);
    font_draw(f, r, "Reset all", L.x + 16, kb_ty(cy, px), px, FONT_SEMIBOLD, n ? kb_row_fg(th, foc) : kb_row_muted(th, foc));
    font_draw_right(f, r, m, L.x + L.w - 16, kb_ty(cy, L.px3), L.px3, FONT_MEDIUM, kb_row_muted(th, foc));
}

/* The new look: a page of rows, the chosen one explained under them. */
static void render_dots(app_ctx_t *ctx, SDL_Renderer *r, int cnt, int n) {
    dk_t k = gd_kit(ctx, r);
    char s[300] = "";
    gd_page(&k);
    if (cnt <= 0) {
        dk_empty(&k, (SDL_Rect){6, 6, 1012, 692}, "chip", "No core options", "This emulator sets itself up automatically. There is nothing to change.");
        return;
    }
    dk_head(&k, "Core options", gp_core_name());
    ol_t o = lay();
    follow(cnt, o.vis);
    for (int i = g_scroll; i < cnt && i < g_scroll + o.vis; ++i) {
        const ra_core_opt_t *op = retroarch_opt_get(i);
        char v[120];
        if (changed(i)) snprintf(v, sizeof(v), "%.50s, was %.50s", op->vals[op->cur], op->vals[op->def]);
        else snprintf(v, sizeof(v), "%s", op->vals[op->cur]);
        if (v[0] >= 'a' && v[0] <= 'z') v[0] = (char)(v[0] - 32);
        dk_row_t w = {.label = op->label, .value = v};
        dk_row(&k, (SDL_Rect){12, o.y0 + (i - g_scroll) * o.pitch, 1000, o.rh}, &w, i == g_sel, 0);
    }
    SDL_Rect q = {12, o.y0 + (cnt < o.vis ? cnt : o.vis) * o.pitch, 1000, o.foot_h};
    if (g_armed) {
        SDL_Color c = kb_armed_row(r, k.th, q.x, q.y, q.w, q.h, 0);
        snprintf(s, sizeof(s), "%s %d option%s", ui_ab("Press A again to reset"), n, n == 1 ? "" : "s");
        gd_center(&k, s, SCREEN_W / 2, q.y + q.h / 2, 900, ui_px(22), FONT_SEMIBOLD, c);
    } else {
        snprintf(s, sizeof(s), n ? "%d changed" : "Nothing changed", n);
        dk_row(&k, q, &(dk_row_t){.label = "Reset all", .value = s, .off = !n}, g_sel == cnt, 1);
    }
    const ra_core_opt_t *op = retroarch_opt_get(g_sel);
    if (op && changed(g_sel)) snprintf(s, sizeof(s), "%s. It was %s, X puts that back.", op->label, op->vals[op->def]);
    else if (op) snprintf(s, sizeof(s), "%s. As the emulator starts out.", op->label);
    else snprintf(s, sizeof(s), "%s", n ? "Puts every option back to how the emulator starts out." : "Every option is as the emulator starts out.");
    gd_help(&k, s);
}

void games_core_opts_render(app_ctx_t *ctx, SDL_Renderer *r, char *help, size_t hcap) {
    const theme_t *th = app_theme(ctx);
    gp_lay_t L = gp_lay();
    int cnt = retroarch_opt_count(), n = gp_opts_changed();
    if (ui_dots()) { render_dots(ctx, r, cnt, n); return; }
    char pos[24] = "";
    if (cnt > 0 && g_sel < cnt) snprintf(pos, sizeof(pos), "%d of %d", g_sel + 1, cnt);
    else if (cnt > 0) snprintf(pos, sizeof(pos), cnt == 1 ? "1 option" : "%d options", cnt);
    gp_header(ctx, r, "Core options", pos, th->muted);
    if (cnt <= 0) {
        empty_state_t es = {PH_GEAR, "No core options", "This core uses automatic defaults\nwith no configurable options.", NULL, NULL};
        empty_state_render(r, app_font(ctx), th, L.x, L.top + 20, L.w, 420, &es);
        snprintf(help, hcap, "This core configures itself.");
        return;
    }
    ol_t o = lay();
    follow(cnt, o.vis);
    int foot = g_sel == cnt, y = foot ? o.foot_y : o.y0 + (g_sel - g_scroll) * o.pitch;
    for (int k = 0; k < o.vis && g_scroll + k < cnt; ++k) kb_row(r, th, L.x, o.y0 + k * o.pitch, L.w, o.rh, 0);
    if (!g_armed) kb_row(r, th, L.x, o.foot_y, L.w, o.foot_h, 0);
    gui_slide_hold(&g_slide, NULL, &g_last, g_sel, cnt > 1 ? cnt : 0);
    if (g_armed) kb_slide_jump(&g_slide);
    else kb_focus_slide(r, th, &g_slide, L.x, y, L.w, foot ? o.foot_h : o.rh);
    for (int k = 0; k < o.vis && g_scroll + k < cnt; ++k) draw_option(ctx, r, &o, g_scroll + k, o.y0 + k * o.pitch);
    draw_foot(ctx, r, &o, foot, n);

    const ra_core_opt_t *op = retroarch_opt_get(g_sel);
    if (op && changed(g_sel)) snprintf(help, hcap, "%s\nDefault: %s. X puts it back.", op->label, op->vals[op->def]);
    else if (op) snprintf(help, hcap, "%s\nthis is the default.", op->label);
    else if (g_armed) snprintf(help, hcap, "%s", ui_ab("A puts every option back to its default. B keeps them."));
    else snprintf(help, hcap, "%s", n ? "Puts every option back to its default. It asks once more." : "Every option is at its default.");
}

const char *games_core_opts_hint(void) {
    int cnt = retroarch_opt_count();
    if (cnt <= 0) return "[B] Back";
    if (g_armed) return "[A] Reset All  [B] Keep";
    if (g_sel >= cnt) return gp_opts_changed() ? "[A] Reset All  [B] Back" : "[Up/Dn] Move  [B] Back";
    if (changed(g_sel)) return "[</>] Change  [X] Default  [Y] Reset All  [B] Back";
    return gp_opts_changed() ? "[</>] Change  [Y] Reset All  [B] Back" : "[</>] Change  [Up/Dn] Move  [B] Back";
}
