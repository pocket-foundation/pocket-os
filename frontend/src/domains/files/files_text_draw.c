/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files text viewer drawing: a header line (name, size, lines, notes), the
 * page of wrapped rows on a flat surface, wrapped continuations indented
 * 24 px, the first and last row cut at the edge of the text box. */
#include "domains/files/files_text.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>

static void header(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    int c = ui_console(), cy = c ? TOPBAR_H + 8 + 24 : 106, np = c ? ui_m()->secondary_px : 20, mp = ui_meta_px();
    char sz[32], meta[96];
    fs_fsize(sz, sizeof(sz), (off_t)ft.size, 0);
    if (ft.notext || ft.size == 0) snprintf(meta, sizeof(meta), "%s", sz);
    else snprintf(meta, sizeof(meta), "%s \xC2\xB7 %d%s line%s%s", sz, ft.lines, ft.trunc ? "+" : "", ft.lines == 1 && !ft.trunc ? "" : "s",
                  ft.latin1 ? " \xC2\xB7 latin-1" : "");
    int mw = font_measure_tnum(f, meta, mp, FONT_MEDIUM);
    sprite_icon(r, ICON_LIST, c ? 28 : 24, 32 + 14, cy, th->text);
    font_draw_ellipsis(f, r, ft.name, 32 + 40, kb_ty(cy, np), SCREEN_W - 64 - 40 - mw - 24, np, FONT_SEMIBOLD, th->text);
    font_draw_tnum_right(f, r, meta, SCREEN_W - 32, kb_ty(cy, mp), mp, FONT_MEDIUM, th->muted);
}

void ft_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    header(ctx, r);
    int x, y, w, h;
    ft_area(&x, &y, &w, &h);
    int note = ft_note_h();
    draw_rrect(r, 32, y - note - 14, SCREEN_W - 64, h + note + 28, ui_console() ? 22 : 16, th->surface);
    if (ft.notext) {
        empty_state_t es = {PH_FILE_TEXT, "This doesn't look like text.", "It may be a program or a picture: viewing it shows symbols.",
                            NULL, "[A] View Anyway   [B] Close"};
        empty_state_render(r, f, th, 32, y, SCREEN_W - 64, h, &es);
        return;
    }
    if (ft.size == 0 || (ft.n <= 1 && ft.buf && !ft.buf[0])) {
        empty_state_t es = {PH_FILE_TEXT, "This file is empty.", "There is nothing in it to show.", NULL, "[B] Back"};
        empty_state_render(r, f, th, 32, y, SCREEN_W - 64, h, &es);
        return;
    }
    ft_page(ctx, r);
}

/* The rows of text in ft_area(), scrolled. */
void ft_page(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    int x, y, w, h, note = ft_note_h(), mp = ui_meta_px();
    ft_area(&x, &y, &w, &h);
    if (note) {   /* above the text: the rest of the file is not read */
        int ny = y - note;
        draw_rrect(r, x - 8, ny - 4, w + 16, mp + 18, 10, th->track);
        font_draw(f, r, "Showing the first 1 MB of this file", x, kb_ty(ny - 4 + (mp + 18) / 2, mp), mp, FONT_MEDIUM, th->text);
    }
    ft_tick(ctx);
    int px = ft_px(), step = ft_step(), ry = y - ft.off;
    SDL_Rect box = {32, y, SCREEN_W - 64, h};
    SDL_RenderSetClipRect(r, &box);
    static int st[FT_ROWS];
    char row[FT_CHUNK + 1];
    for (int i = ft.top; i < ft.n && ry < y + h; ++i) {
        const char *s = ft.buf + ft.line[i];
        int n = ft_rows(f, i, st, FT_ROWS), len = (int)strlen(s), cont = i > 0 && ft.lno[i] == ft.lno[i - 1];
        for (int k = (i == ft.top ? ft.sub : 0); k < n && ry < y + h; ++k, ry += step) {
            int a = st[k], b = k + 1 < n ? st[k + 1] : len;
            memcpy(row, s + a, (size_t)(b - a)); row[b - a] = '\0';
            int ind = (k > 0 || cont) ? 24 : 0;
            font_draw(f, r, row, x + ind, kb_ty(ry + step / 2, px), px, FONT_REGULAR, th->text);
        }
    }
    SDL_RenderSetClipRect(r, NULL);
}
