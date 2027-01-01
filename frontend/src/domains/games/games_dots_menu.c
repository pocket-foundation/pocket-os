/* SPDX-License-Identifier: AGPL-3.0-only */
/* The Y menu of Games in the new look (games_dots.h): a panel at the bottom with three columns that keep their places,
 * this game, this system, all games. What is in them and what they do is games_opts.c's. */
#include "core/dots.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/moves.h"
#include "core/ui.h"
#include "domains/games/games_dots.h"

#include <string.h>

#define CX(c) (22 + (c) * 332)
#define CW    318

static void row(const dk_t *k, SDL_Rect q, const gd_row_t *o, int foc, int last) {
    const theme_t *th = k->th;
    SDL_Color ink = foc ? th->inv_fg : th->text, mu = foc ? th->inv_muted : th->muted;
    int x = q.x + 70, w = q.x + q.w - (o->go ? 38 : 14) - x, cy = q.y + q.h / 2, px = ui_px(21), sp = ui_px(17), up = o->sub[0] ? sp / 2 + 2 : 0;
    if (foc) draw_rrect(k->r, q.x, q.y, q.w, q.h, 18, th->inv_fill);
    else if (!last) dots_line(k->r, x, q.y + q.h + 1, q.x + q.w - 14 - x, th->track);
    dots_pic(k->r, o->pic, q.x + 35, cy, 2.1f, ink, DOTS_CENTER);
    while (px > 16 && font_measure(k->f, o->label, px, FONT_SEMIBOLD) > w) --px;
    while (sp > 16 && font_measure(k->f, o->sub, sp, FONT_MEDIUM) > w) --sp;
    font_draw_ellipsis(k->f, k->r, o->label, x, kb_ty(cy - up, px), w, px, FONT_SEMIBOLD, ink);
    if (up) font_draw_ellipsis(k->f, k->r, o->sub, x, kb_ty(cy + px / 2 + 2, sp), w, sp, FONT_MEDIUM, mu);
    if (o->go) font_draw_right(k->f, k->r, "\xE2\x80\xBA", q.x + q.w - 16, kb_ty(cy, 30) - 2, 30, FONT_MEDIUM, ink);
}

void gd_menu(const dk_t *k, const gd_col_t col[3], int x, int y, const char *foot) {
    const theme_t *th = k->th;
    int rows = 1, hp = ui_px(22), fp = 16, head = ui_px(62), rh = ui_px(62), fh = ui_px(38);
    for (int c = 0; c < 3; ++c) if (col[c].n > rows) rows = col[c].n;
    int h = head + rows * (rh + 4) + fh, y0 = DK_BOT - 6 - h;
    mv_clip_t clip;
    kb_veil(k->r, th, 0, 0, SCREEN_W, DK_BOT);
    mv_sheet_begin(k->r, (SDL_Rect){6, y0, 1012, h}, &clip);
    draw_rrect(k->r, 6, y0, 1012, h, 24, th->surface);
    for (int c = 0; c < 3; ++c) {
        font_draw_ellipsis(k->f, k->r, col[c].head, CX(c) + 16, kb_ty(y0 + head / 2 + 2, hp), CW - 24, hp, FONT_SEMIBOLD, c == x ? th->text : th->muted);
        for (int i = 0; i < col[c].n; ++i)
            row(k, (SDL_Rect){CX(c), y0 + head + i * (rh + 4), CW, rh}, &col[c].row[i], c == x && i == y, i == col[c].n - 1);
        if (col[c].n) continue;
        int cy = y0 + head + rh / 2, px = ui_px(20);
        dots_pic(k->r, "list", CX(c) + 35, cy, 2.1f, th->muted, DOTS_CENTER);
        while (px > 16 && font_measure(k->f, col[c].none, px, FONT_MEDIUM) > CW - 84) --px;
        font_draw_ellipsis(k->f, k->r, col[c].none, CX(c) + 70, kb_ty(cy, px), CW - 80, px, FONT_MEDIUM, th->muted);
    }
    font_draw_ellipsis(k->f, k->r, foot, CX(0) + 16, kb_ty(y0 + h - fh / 2 - 2, fp), 960, fp, FONT_REGULAR, th->muted);
    mv_sheet_end(k->r, &clip);
}
