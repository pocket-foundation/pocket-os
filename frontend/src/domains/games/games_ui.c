/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/games/games_ui.h"
#include "core/icons.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>

void gui_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int focused) {
    if (focused) kb_focus_row(r, th, x, y, w, h);
    else         draw_rrect(r, x, y, w, h, KB_R_ROW, th->surface);
}

void gui_stepper(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h,
                 const char *val, int focused) {
    draw_rrect(r, x, y, w, h, 10, th->track);
    SDL_Color chev = focused ? th->text : th->muted;
    icon_chevron_left(r, x + 16, y + h / 2, 10, chev);
    icon_chevron_right(r, x + w - 16, y + h / 2, 10, chev);
    int max_w = w - 56, ty = kb_ty(y + h / 2, 16);
    if (font_measure(f, val, 16, FONT_MEDIUM) <= max_w)
        font_draw_center(f, r, val, x + w / 2, ty, 16, FONT_MEDIUM, th->text);
    else
        font_draw_ellipsis(f, r, val, x + 28, ty, max_w, 16, FONT_MEDIUM, th->text);
}

void gui_transport(SDL_Renderer *r, const theme_t *th, int rx, int y, int h, int playing, int focused) {
    int cy = y + h / 2;
    SDL_Color dim = focused ? kb_row_fg(th, 1) : th->muted;
    sprite_glyph(r, GLYPH_NEXT, 24, rx - 18, cy, dim);
    SDL_Color lg = kb_key_r(r, th, rx - 18 - 24 - 56, cy - 18, 56, 36, 10, KEY_PLAY, 0);
    sprite_glyph(r, playing ? GLYPH_PAUSE : GLYPH_PLAY, 24, rx - 18 - 24 - 28, cy, lg);
    sprite_glyph(r, GLYPH_PREV, 24, rx - 18 - 24 - 56 - 24, cy, dim);
}

int gui_tag(SDL_Renderer *r, font_ctx_t *f, int x, int y, const char *tag) {
    char t[16];
    kb_copy(t, sizeof(t), tag);
    int w = font_measure(f, t, 16, FONT_MEDIUM) + 16;
    draw_rrect(r, x, y, w, 26, 8, (SDL_Color){10, 10, 10, 255});
    font_draw(f, r, t, x + 8, kb_ty(y + 13, 16), 16, FONT_MEDIUM, (SDL_Color){216, 216, 212, 255});
    return w;
}

void gui_header(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
                int back, const char *title, const char *badge, SDL_Color badge_col) {
    int tx = x;
    if (back) { icon_chevron_left(r, x + 8, y + 18, 14, th->esc_ink); tx = x + 28; }
    font_draw(f, r, title, tx, kb_ty(y + 18, 24), 24, FONT_SEMIBOLD, th->text);
    if (badge && badge[0]) font_draw_right(f, r, badge, x + w, kb_ty(y + 18, 16), 16, FONT_MEDIUM, badge_col);
}

int gui_wrap(SDL_Renderer *r, font_ctx_t *f, const char *text, int x, int y, int w, int px, int line_h, int max_lines,
             int style, SDL_Color c) {
    return kb_wrap(r, f, text, x, y, w, px, line_h, max_lines, style, c);
}

/* ---- console ui ---- */

#define SH_X   56
#define SH_PAD 24
#define SH_TOP 22

void gui_sheet_open(motion_t *mo) { motion_set(mo, 0.0f); motion_to(mo, 1.0f, MO_SHEET); }

int gui_sheet_h(int n, int extra) {
    const ui_metrics_t *m = ui_m();
    return SH_TOP + m->title_px + 18 + n * (m->row_h_sm + m->row_gap) + 14 + extra;
}

int gui_sheet(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int h, const char *title,
              const char *sub, motion_t *mo, int *x, int *w) {
    const ui_metrics_t *m = ui_m();
    int bot = ui_content_bot(), maxh = bot - ui_content_top() - 8;
    if (h > maxh) h = maxh;
    float p = mo ? motion_get(mo) : 1.0f;
    int dy = (int)((1.0f - p) * motion_dx(40));
    kb_veil(r, th, 0, 0, SCREEN_W, bot);
    int y = bot - h + dy;
    SDL_Rect keep, clip = {0, 0, SCREEN_W, bot};
    int had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &keep);
    SDL_RenderSetClipRect(r, &clip);
    draw_rrect_bordered(r, SH_X, y, SCREEN_W - 2 * SH_X, h + 40, 30, KB_PANEL_EDGE, th->bg, th->control);
    SDL_RenderSetClipRect(r, had ? &keep : NULL);
    int tx = SH_X + SH_PAD + 6, ty = y + SH_TOP;
    int tw = font_measure(f, title, m->title_px, FONT_SEMIBOLD);
    font_draw(f, r, title, tx, ty, m->title_px, FONT_SEMIBOLD, th->text);
    if (sub && sub[0])
        font_draw_ellipsis(f, r, sub, tx + tw + 14, ty + m->title_px - m->secondary_px - 1,
                           SCREEN_W - 2 * SH_X - 2 * SH_PAD - tw - 26, m->secondary_px, FONT_MEDIUM, th->muted);
    if (x) *x = SH_X + SH_PAD;
    if (w) *w = SCREEN_W - 2 * SH_X - 2 * SH_PAD;
    return ty + m->title_px + 18;
}

void gui_big_row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h,
                 const char *label, const char *value, int focused) {
    const ui_metrics_t *m = ui_m();
    kb_row(r, th, x, y, w, h, focused);
    int vw = 0, cy = y + h / 2;
    if (value && value[0]) {
        vw = font_measure(f, value, m->secondary_px, FONT_MEDIUM);
        if (vw > w * 46 / 100) vw = w * 46 / 100;
        font_draw_ellipsis(f, r, value, x + w - m->row_pad - vw, kb_ty(cy, m->secondary_px), vw,
                           m->secondary_px, FONT_MEDIUM, kb_row_muted(th, focused));
        vw += 20;
    }
    font_draw_ellipsis(f, r, label, x + m->row_pad, kb_ty(cy, m->primary_px), w - 2 * m->row_pad - vw,
                       m->primary_px, FONT_SEMIBOLD, kb_row_fg(th, focused));
}

int gui_slide_hold(kb_slide_t *s, const motion_t *scroll, int *last, int sel, int wrap_span) {
    int prev = *last;
    *last = sel;
    if (prev == sel) return 0;
    int d = sel > prev ? sel - prev : prev - sel;
    if (prev < 0 || (wrap_span > 0 && d >= wrap_span) || motion_running(&s->y) || (scroll && motion_running(scroll))) {
        kb_slide_jump(s);
        return 1;
    }
    return 0;
}

static int keycap(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int cy, const char *k) {
    int px = ui_px(20), w = font_measure(f, k, px, FONT_BOLD) + 24;
    if (w < 44) w = 44;
    draw_rrect(r, x, cy - 22, w, 44, 22, th->surface_2);
    font_draw_center(f, r, k, x + w / 2, kb_ty(cy, px), px, FONT_BOLD, th->text);
    return w;
}

static int g_tabs_end = 32;

void gui_tabs(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const char *const *lb, int n, int tab) {
    if (!ui_console()) { g_tabs_end = 32; kb_tabs(r, f, th, 32, 80, 960, lb, n, tab, NULL); return; }
    int cy = 114, px = ui_px(20), x = 32 + keycap(r, f, th, 32, cy, "L1") + 10;
    for (int i = 0; i < n; ++i) {
        int cur = i == tab, w = font_measure(f, lb[i], px, FONT_BOLD) + 40;
        if (cur) draw_rrect(r, x, cy - 24, w, 48, 24, th->surface_2);
        font_draw_center(f, r, lb[i], x + w / 2, kb_ty(cy, px), px, FONT_BOLD, cur ? th->text : th->muted);
        x += w + 4;
    }
    g_tabs_end = x + 6 + keycap(r, f, th, x + 6, cy, "R1");
}

int gui_tabs_room(font_ctx_t *f, const char *text, int px) { return 992 - font_measure(f, text, px, FONT_MEDIUM) >= g_tabs_end + 16; }
