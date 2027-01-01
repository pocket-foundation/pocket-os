/* SPDX-License-Identifier: AGPL-3.0-only */
/* Rows, menus and questions of the new Console UI (core/dkit.h). */
#include "core/dkit.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/moves.h"
#include "core/types.h"
#include "core/ui.h"

#include <string.h>

void dk_plate(const dk_t *k, SDL_Rect q, int line_x, int foc, int last) {
    if (kb_row_focused(foc)) kb_focus_row(k->r, k->th, q.x, q.y, q.w, q.h);
    else if (!last) dots_line(k->r, line_x, q.y + q.h + 1, q.x + q.w - 10 - line_x, k->th->track);
}

/* Sizes, counts and times: the typewriter face, so they stand under each other. */
static int figures(const char *s) {
    size_t n = strspn(s, "0123456789.,:% -");
    return n > 0 && (!s[n] || !strcmp(s + n, "KB") || !strcmp(s + n, "MB") || !strcmp(s + n, "GB"));
}

static void arrow(const dk_t *k, int x, int cy, SDL_Color c) {
    if (!dots_have(k->r, "chevron>") && dots_open(11, 20)) {
        for (int i = 0; i <= 28; ++i) { float t = (float)i / 14; dots_put(2 + 7 * (t < 1 ? t : 2 - t), 3 + 7 * t, 3.4f); }
        dots_close(k->r, "chevron>");
    }
    dots_show(k->r, "chevron>", x, cy - 10, c);
}

int dk_row(const dk_t *k, SDL_Rect q, const dk_row_t *w, int foc, int last) {
    int on = kb_row_focused(foc), px = ui_px(22), vp = ui_px(18), sp = ui_px(18), cy = q.y + q.h / 2, rx = q.x + q.w - 18;
    SDL_Color fg = w->danger ? (on ? k->th->inv_fg : k->th->danger_ink) : kb_row_fg(k->th, foc), mu = kb_row_muted(k->th, foc);
    if (w->off) fg = mu;
    int x = q.x + (w->pic ? 76 : w->art_w ? w->art_w + 26 : 18);
    dk_plate(k, q, x, foc, last);
    if (w->pic) dots_pic(k->r, w->pic, q.x + 38, cy, 2.3f, fg, DOTS_CENTER);
    if (w->go) { arrow(k, rx - 11, cy, on ? k->th->inv_fg : k->th->muted); rx -= 26; }
    if (w->value && w->value[0]) {
        int style = figures(w->value) ? FONT_MONO : FONT_MEDIUM, room = (rx - x) * 6 / 10, vw = font_measure(k->f, w->value, vp, style);
        if (vw > room) vw = room;
        font_draw_ellipsis(k->f, k->r, w->value, rx - vw, kb_ty(cy, vp), vw + 1, vp, style, mu);
        rx -= vw + 14;
    }
    if (w->live) { dots_pic(k->r, "bars", rx, cy, 2.3f, DOTS_LIVE, DOTS_RIGHT); rx -= 40; }
    int two = w->sub && w->sub[0], ty = two ? cy - sp * 6 / 10 - 1 : cy;
    font_draw_ellipsis(k->f, k->r, w->label, x, kb_ty(ty, px), rx - x, px, FONT_SEMIBOLD, fg);
    if (two) font_draw_ellipsis(k->f, k->r, w->sub, x, kb_ty(cy + px * 6 / 10 + 1, sp), rx - x, sp, FONT_MEDIUM, mu);
    return x;
}

void dk_menu(const dk_t *k, const char *title, const dk_row_t *rows, int n, int sel) {
    int rh = ui_px(62), step = rh + 4, vis = n;
    while (vis > 1 && 84 + vis * step > DK_BOT - 60) --vis;
    int first = sel - vis / 2, h = 80 + vis * step, y = DK_BOT - 6 - h, px = ui_px(26);
    if (first > n - vis) first = n - vis;
    if (first < 0) first = 0;
    mv_clip_t c;
    kb_veil(k->r, k->th, 0, 0, SCREEN_W, DK_BOT);
    mv_sheet_begin(k->r, (SDL_Rect){192, y, 640, h}, &c);
    draw_rrect(k->r, 192, y, 640, h, 24, k->th->surface);
    font_draw_ellipsis(k->f, k->r, title, 228, kb_ty(y + 40, px), 568, px, FONT_SEMIBOLD, k->th->text);
    for (int i = 0; i < vis; ++i)
        dk_row(k, (SDL_Rect){208, y + 70 + i * step, 608, rh}, &rows[first + i], first + i == sel, i == vis - 1);
    mv_sheet_end(k->r, &c);
}

void dk_ask(const dk_t *k, const char *title, const char *body, const char *no, const char *yes, int sel, int danger) {
    const int w = 764, pad = 38;
    dk_t dry = {NULL, k->f, k->th};
    SDL_Color t = k->th->text;
    int kh = ui_px(72), px = ui_px(23), th = dk_title(&dry, title, 0, 0, w - 2 * pad, 44, 30, 2, t);
    int bh = dk_text(&dry, body, 0, 0, w - 2 * pad, 22, 5, FONT_MEDIUM, t), h = 34 + th + 14 + bh + 34 + kh + 20;
    int x = (SCREEN_W - w) / 2, y = (DK_BOT - h) / 2, kw = (w - 40 - 12) / 2;
    kb_veil(k->r, k->th, 0, 0, SCREEN_W, DK_BOT);
    draw_rrect(k->r, x, y, w, h, 26, k->th->surface);
    dk_title(k, title, x + pad, y + 34, w - 2 * pad, 44, 30, 2, t);
    dk_text(k, body, x + pad, y + 34 + th + 14, w - 2 * pad, 22, 5, FONT_MEDIUM, k->th->muted);
    for (int i = 0; i < 2; ++i) {
        int bx = x + 20 + i * (kw + 12), by = y + h - 20 - kh, on = i == sel;
        SDL_Color bg = !on ? k->th->surface_2 : i && danger ? k->th->danger : k->th->inv_fill;
        SDL_Color fg = !on ? (i && danger ? k->th->danger_ink : t) : i && danger ? k->th->danger_fg : k->th->inv_fg;
        draw_rrect(k->r, bx, by, kw, kh, 18, bg);
        font_draw_center(k->f, k->r, i ? yes : no, bx + kw / 2, kb_ty(by + kh / 2, px), px, FONT_SEMIBOLD, fg);
    }
}
