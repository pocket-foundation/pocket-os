/* SPDX-License-Identifier: AGPL-3.0-only */
/* The list of a game's achievements (achv_list.h). */
#include "domains/games/achv_list.h"
#include "domains/games/achv_list_priv.h"
#include "domains/games/achv_pic.h"
#include "domains/games/games_cheats_priv.h"
#include "domains/games/games_time.h"
#include "domains/games/games_ui.h"

#include <stdio.h>

static achv_set_t g_s;
static char       g_title[128];
static int        g_open, g_sel, g_first, g_last;
static kb_slide_t g_slide;

static int row_h(void)  { return ui_px(88); }
static int pitch(void)  { return row_h() + 8; }
static int top(void)    { return ui_content_top() + 16 + ui_px(44) + 14; }
static int fits(void)   { if (ui_dots()) return achv_dots_fits(); int n = (ui_content_bot() - 8 - top() + 8) / pitch(); return n < 1 ? 1 : n; }

int achv_list_open(const char *key, const char *title) {
    achv_data_free(&g_s);
    g_open = achv_data_load(key, &g_s);
    snprintf(g_title, sizeof(g_title), "%s", title ? title : "");
    g_sel = g_first = 0; g_last = -1;
    kb_slide_jump(&g_slide);
    return g_open;
}
void achv_list_show(unsigned id) {
    for (int i = 0; i < g_s.n; ++i) if (g_s.v[i].id == id) g_sel = i;
    ui_scroll_follow(&g_first, g_sel, fits(), g_s.n);
}
void achv_list_pictures(void) {
    for (int i = 0; i < g_s.n; ++i) achv_pic_want(g_s.v[i].badge);
    achv_pic_get();
}
void achv_list_close(void) { if (g_open) achv_pic_free(); g_open = 0; achv_data_free(&g_s); }
int  achv_list_shown(void) { return g_open; }

void achv_list_action(input_action_t act) {
    if (act == ACT_BACK) achv_list_close();
    else if (ui_list_nav(act, &g_sel, g_s.n, fits())) ui_scroll_follow(&g_first, g_sel, fits(), g_s.n);
}

const char *achv_list_hint(void) { return g_s.n > fits() ? "[Left/Right] Page  [B] Back" : "[B] Back"; }

static void row(app_ctx_t *ctx, SDL_Renderer *r, const achv_item_t *a, int y, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    int h = row_h(), pic = h - 24, tp = ui_px(26), sp = ui_px(20), mid = y + h / 2, rx = SCREEN_W - 32 - 26, x = 32 + 12;
    char v[40] = "";
    achv_pic_draw(r, a->badge, !a->at, x, mid - pic / 2, pic, th->surface_2, th->muted);
    if (a->at > 1) games_day_text((time_t)a->at, v, sizeof(v));
    if (!v[0]) { if (a->at) snprintf(v, sizeof(v), "Unlocked"); else snprintf(v, sizeof(v), a->points == 1 ? "1 point" : "%d points", a->points); }
    int vw = font_draw_right(f, r, v, rx, kb_ty(mid, sp), sp, FONT_SEMIBOLD, mu), pair = tp + sp + 6;
    x += pic + 20;
    font_draw_ellipsis(f, r, a->title, x, kb_ty(mid - pair / 2 + tp / 2, tp), rx - vw - 24 - x, tp, FONT_BOLD, fg);
    font_draw_ellipsis(f, r, a->text, x, kb_ty(mid + pair / 2 - sp / 2, sp), rx - vw - 24 - x, sp, FONT_MEDIUM, mu);
}

void achv_list_render(app_ctx_t *ctx, SDL_Renderer *r, int bands) {
    if (!g_open) return;
    if (ui_dots()) {
        char m[24];
        achv_dots_render(ctx, r, &g_s, g_title, g_sel, g_first);
        snprintf(m, sizeof(m), "%d of %d", g_sel + 1, g_s.n);
        if (bands) gc_hintbar(ctx, r, achv_list_hint(), g_s.n > fits() ? m : NULL);
        return;
    }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    draw_rect(r, 0, bands ? 0 : ui_content_top(), SCREEN_W, bands ? SCREEN_H : ui_content_bot() - ui_content_top(), th->bg);
    int np = ui_px(44), sp = ui_px(22), cy = ui_content_top() + 16 + np / 2, x = 34, rx = SCREEN_W - 34;
    char b[24];
    snprintf(b, sizeof(b), " of %d", g_s.all);
    rx -= font_draw_right(f, r, b, rx, kb_ty(cy + (np - sp) / 3, sp), sp, FONT_MEDIUM, th->muted);
    snprintf(b, sizeof(b), "%d", g_s.got);
    rx -= font_draw_right(f, r, b, rx, kb_ty(cy, np), np, FONT_BOLD, th->text);
    font_draw_ellipsis(f, r, bands ? "" : g_title, x, kb_ty(cy, ui_px(28)), rx - 24 - x, ui_px(28), FONT_BOLD, th->text);
    int n = fits(), ph = pitch(), y0 = top();
    gui_slide_hold(&g_slide, NULL, &g_last, g_sel, n - 1);
    achv_pic_begin();
    for (int i = g_first; i < g_s.n && i < g_first + n; ++i) kb_row(r, th, 32, y0 + (i - g_first) * ph, SCREEN_W - 64, row_h(), 0);
    kb_focus_slide(r, th, &g_slide, 32, y0 + (g_sel - g_first) * ph, SCREEN_W - 64, row_h());
    for (int i = g_first; i < g_s.n && i < g_first + n; ++i) row(ctx, r, &g_s.v[i], y0 + (i - g_first) * ph, i == g_sel);
    if (!bands) return;
    gc_band(ctx, r, g_title, "/ Achievements", NULL, 0);
    snprintf(b, sizeof(b), "%d / %d", g_sel + 1, g_s.n);
    gc_hintbar(ctx, r, achv_list_hint(), g_s.n > n ? b : NULL);
}
