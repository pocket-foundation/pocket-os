/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The reader's shelf level: the two tabs, their empty states, and the shelf
 * tab's wall of 2:3 covers. A cover is shown whole on a mat, never cropped; a
 * book without one gets a plain cover that names it (title and author), so no
 * art is invented. A book in progress carries a yellow bar along the foot of
 * its cover. Console UI: 4 across, the title and author (or how far it is
 * read) under each cover, the next row peeks in. Modern UI: 6 across in two
 * rows, no captions, and a strip under the wall for the focused book. Rows
 * glide (MO_SCROLL); focus is the kit's cell focus. Reading now: ebook_now.c. */
#include "domains/ebook/ebook_priv.h"
#include "domains/ebook/ebook_cover.h"
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_store.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/motion.h"
#include "core/tabbar.h"
#include "core/types.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

int eb_pct(const book_t *b) { return (b->total_pages > 0 && b->cur_page > 0) ? (b->cur_page * 100 / b->total_pages) : 0; }

int eb_has_author(const book_t *b) {
    return b->author[0] && strcasecmp(b->author, "unknown author") && strcasecmp(b->author, "comic") && strcasecmp(b->author, "pdf document");
}

static int started(const book_t *b) { return b->cur_page > 0 && b->cur_page * 1000 < b->total_pages * 995; }

void eb_book_status(const book_t *b, char *out, size_t cap) {
    int p = eb_pct(b);
    if (b->cur_page <= 0) snprintf(out, cap, "Not started");
    else if (!started(b)) snprintf(out, cap, "Finished");
    else snprintf(out, cap, "%d%% read", p < 1 ? 1 : p);
}

/* What kind of file it is ("EPUB", "CBZ"), small in the cover's lower right corner. */
#define TAG_H 26
static int tag_w(app_ctx_t *ctx, const book_t *b) { return b->fmt[0] ? font_measure(app_font(ctx), b->fmt, 16, FONT_BOLD) + 18 : 0; }

static void tag(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int x, int y, int w, int h) {
    int tw = tag_w(ctx, b), ty = y + h - TAG_H - 14;
    if (!tw || w < 90) return;
    draw_rrect(r, x + w - tw - 8, ty, tw, TAG_H, 8, (SDL_Color){16, 17, 22, 225});
    font_draw(app_font(ctx), r, b->fmt, x + w - tw + 1, kb_ty(ty + TAG_H / 2, 16), 16, FONT_BOLD, (SDL_Color){236, 236, 240, 255});
}

/* No art: a plain cover with a spine in one of three accents (by title; never red, which means trouble), the title and the author. */
static void plain_cover(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int x, int y, int w, int h) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    unsigned hs = 5381;
    for (const unsigned char *p = (const unsigned char *)b->title; *p; ++p) hs = hs * 33u + *p;
    hs ^= hs >> 15; hs *= 2246822519u; hs ^= hs >> 13;
    const SDL_Color acc[3] = {th->accent, th->esc, th->play};
    int sp = w / 17, pad = w / 13, tp = w >= 190 ? 24 : w >= 150 ? 20 : 16, ap = w >= 190 ? 20 : 16;
    int tx = x + sp + pad, tw = w - sp - 2 * pad;
    draw_rect(r, x, y, w, h, th->surface_2);
    draw_rect(r, x, y, sp, h, acc[hs % 3]);
    kb_wrap(r, f, b->title, tx, y + pad + 4, tw, tp, tp + 6, w >= 150 ? 5 : 6, FONT_SEMIBOLD, th->text);
    if (eb_has_author(b))
        font_draw_ellipsis(f, r, b->author, tx, y + h - pad - ap - 6, x + w - tag_w(ctx, b) - 16 - tx, ap, FONT_MEDIUM, th->muted);
}

static int g_grow_from;   /* > 0: the focused cover, made for a box this wide, is scaled up into its grown box */

void eb_draw_cover(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int x, int y, int w, int h, int bar) {
    const theme_t *th = app_theme(ctx);
    SDL_Texture *ct = b->kind != BK_OTHER ? eb_cover_get(r, b->path) : NULL;
    if (ct) {
        int tw = w, tH = h;
        SDL_QueryTexture(ct, NULL, NULL, &tw, &tH);
        if (g_grow_from > 0 && tw <= g_grow_from) { tH = tH * w / g_grow_from; tw = tw * w / g_grow_from; }
        if (tw > w || tH > h) {   /* made for another box (the other interface, Home): fit it */
            if ((long)tw * h > (long)tH * w) { tH = (int)((long)tH * w / tw); tw = w; } else { tw = (int)((long)tw * h / tH); tH = h; }
        }
        if (tw < w || tH < h) draw_rect(r, x, y, w, h, th->track);   /* the mat */
        SDL_Rect dst = {x + (w - tw) / 2, y + (h - tH) / 2, tw, tH};
        SDL_RenderCopy(r, ct, NULL, &dst);
    } else if (b->kind != BK_OTHER && !eb_cover_known(b->path)) draw_rect(r, x, y, w, h, th->track);   /* still coming */
    else plain_cover(ctx, r, b, x, y, w, h);
    tag(ctx, r, b, x, y, w, h);
    if (bar && started(b)) {   /* how far it is read, like a video stopped part way */
        int bh = w >= 190 ? 8 : 6, fw = (int)((long)w * b->cur_page / b->total_pages);
        draw_rect(r, x, y + h - bh, w, bh, (SDL_Color){10, 10, 10, 255});
        draw_rect(r, x, y + h - bh, fw < bh ? bh : fw, bh, th->play);
    }
}

typedef struct { int cols, rows, cw, ch, gap, pad, cov_w, cov_h, y, tpx, spx, strip; } wall_geo_t;
static wall_geo_t geo(void) {
    wall_geo_t g;
    int con = ui_console();
    g.cols = eb_cols(); g.gap = con ? 16 : 12; g.pad = con ? 12 : 8;
    g.cw = (SCREEN_W - 64 - (g.cols - 1) * g.gap) / g.cols;
    g.cov_w = g.cw - 2 * g.pad; g.cov_h = g.cov_w * 3 / 2;
    g.tpx = con ? ui_m()->secondary_px : 0; g.spx = con ? ui_m()->meta_px : 0;
    g.ch = g.pad + g.cov_h + (con ? 12 + g.tpx + 6 + g.spx + 4 : 0) + g.pad;
    g.y = con ? KB_TABS_Y + ui_m()->tabs_h + 14 : 142;
    g.rows = con ? 1 : 2;
    g.strip = con ? 0 : 98;
    return g;
}

/* Modern UI: the focused book under the wall (title, author, how far it is read). */
static void info_strip(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int y, int h) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    char st[32], fm[8], sub[96];
    eb_book_status(b, st, sizeof(st));
    kb_upper(fm, sizeof(fm), b->fmt);
    int has = eb_has_author(b);
    snprintf(sub, sizeof(sub), "%s%s%s", has ? b->author : "", has ? " \xC2\xB7 " : "", fm);
    draw_rrect(r, 32, y, SCREEN_W - 64, h, KB_R_ROW, th->surface);
    int sw = font_measure_tnum(f, st, 16, FONT_MEDIUM), rw = started(b) ? 200 : sw;
    font_draw_ellipsis(f, r, b->title, 52, kb_ty(y + 34, 22), SCREEN_W - 104 - rw - 28, 22, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(f, r, sub, 52, kb_ty(y + 66, 16), SCREEN_W - 104 - rw - 28, 16, FONT_MEDIUM, th->muted);
    font_draw_tnum_right(f, r, st, SCREEN_W - 52, kb_ty(y + (started(b) ? 34 : h / 2), 16), 16, FONT_MEDIUM, th->muted);
    if (started(b)) kb_progress(r, th, SCREEN_W - 52 - rw, y + 61, rw, (double)b->cur_page / b->total_pages);
}

static void wall(app_ctx_t *ctx, SDL_Renderer *r, const int *idxs, int cnt) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    wall_geo_t G = geo();
    int con = ui_console(), cols = G.cols, pitch = G.ch + G.gap, sel_row = eb_sel / cols;
    eb_cover_size(G.cov_w);
    static int first;   /* first row in view */
    ui_scroll_follow(&first, sel_row, G.rows, (cnt + cols - 1) / cols);
    static motion_t mo_scroll;
    static int last_cols;
    if (last_cols != cols) { last_cols = cols; motion_set(&mo_scroll, (float)(first * pitch)); }
    int scroll = motion_follow(&mo_scroll, first * pitch, MO_SCROLL);
    int bot = con ? KB_CONTENT_H - 4 : G.y + G.rows * pitch - G.gap + 16;   /* console: the next row peeks in */
    SDL_Rect clip = {0, G.y - 16, SCREEN_W, bot - (G.y - 16)};
    SDL_RenderSetClipRect(r, &clip);
    for (int i = 0; i < cnt; ++i) {
        int cx = 32 + (i % cols) * (G.cw + G.gap), cy = G.y + (i / cols) * pitch - scroll;
        if (cy + G.ch <= clip.y || cy >= bot) continue;
        const book_t *b = &eb_books[idxs[i]];
        int foc = i == eb_sel && !kb_focus_suppressed();
        if (!con) {   /* bare covers: the focused one grows above the focus bar, never a frame */
            SDL_Rect q = {cx + G.pad, cy + G.pad, G.cov_w, G.cov_h};
            if (foc) q = kb_pic_rect(q.x, q.y, q.w, q.h, 2 * G.pad + G.gap);
            g_grow_from = foc ? G.cov_w : 0;
            eb_draw_cover(ctx, r, b, q.x, q.y, q.w, q.h, 1);
            g_grow_from = 0;
            if (foc) kb_focus_bar(r, th, cx + G.pad, q.y + q.h, G.cov_w);
            continue;
        }
        if (foc) kb_focus_cell(r, th, cx, cy, G.cw, G.ch);
        else draw_rrect(r, cx, cy, G.cw, G.ch, 30, th->surface);
        eb_draw_cover(ctx, r, b, cx + G.pad, cy + G.pad, G.cov_w, G.cov_h, 1);
        int ty = cy + G.pad + G.cov_h + 12;
        char sub[112], st[32];
        eb_book_status(b, st, sizeof(st));
        const char *who = eb_has_author(b) ? b->author : "";   /* the kind is on the cover */
        if (b->cur_page > 0 && who[0]) snprintf(sub, sizeof(sub), "%s \xC2\xB7 %s", st, who);
        else snprintf(sub, sizeof(sub), "%s", who[0] ? who : st);
        font_draw_ellipsis(f, r, b->title, cx + G.pad, ty, G.cov_w, G.tpx, foc ? FONT_BOLD : FONT_SEMIBOLD, kb_row_fg(th, foc));
        font_draw_ellipsis(f, r, sub, cx + G.pad, ty + G.tpx + 6, G.cov_w, G.spx, FONT_REGULAR, kb_row_muted(th, foc));
    }
    SDL_RenderSetClipRect(r, NULL);
    if (G.strip) info_strip(ctx, r, &eb_books[idxs[eb_sel]], KB_CONTENT_H - 8 - G.strip, G.strip);
}

void eb_shelf_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { eb_cover_begin_frame(); ebd_shelf(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    eb_cover_begin_frame();
    int r_cnt = eb_shelf_count(1), s_cnt = eb_shelf_count(0);
    const tabbar_item_t tabs[EB_TAB_COUNT] = {{"Reading now", r_cnt > 0 ? r_cnt : -1}, {"Shelf", s_cnt > 0 ? s_cnt : -1}};   /* no "0" counts */
    tabbar_render(r, f, th, TOPBAR_H, TABBAR_TOP, tabs, EB_TAB_COUNT, (int)eb_tab, NULL);
    int about = eb_about_is_open();
    if (about) kb_focus_suppress(1);
    int idxs[MAX_BOOKS], cnt = eb_tab_book_indices(idxs, MAX_BOOKS), y = geo().y;
    if (cnt == 0) {
        int ret = shell_has_return(ctx);
        empty_state_t es;
        if (eb_tab == EB_TAB_READING)
            es = (empty_state_t){PH_BOOK, "Nothing in progress",
                "Open a book from your shelf to start reading.", "Open Shelf",
                ret ? "[A] Open Shelf  [B] Back" : "[A] Open Shelf  [B] Home"};
        else
            es = (empty_state_t){PH_BOOK, "No books yet",
                "Copy EPUB, PDF or CBZ comic files to Books on SD1.", "Open Files",
                ret ? "[A] Open Files  [B] Back" : "[A] Open Files  [B] Home"};
        empty_state_render(r, f, th, 32, y - 8, SCREEN_W - 64, KB_CONTENT_H - y, &es);
    } else {
        if (eb_sel >= cnt) eb_sel = cnt - 1;
        if (eb_tab == EB_TAB_READING) eb_now_render(ctx, r, idxs, cnt, y);
        else wall(ctx, r, idxs, cnt);
    }
    if (about) { kb_focus_suppress(0); eb_about_render(ctx, r); }
}
