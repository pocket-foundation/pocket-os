/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Reading now: the books in progress, the one read last first. A panel on the
 * left shows the focused book (its cover whole, the title on up to three
 * lines, the author, how far it is read and when it was last open); the rows
 * on the right are the books, each with its title, author, when and percent.
 * The same panel-and-rows form as an open album or the video library. The
 * time comes from recent activity; nothing is read from the card here. */
#include "domains/ebook/ebook_priv.h"
#include "domains/ebook/ebook_cover.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/recents.h"
#include "core/types.h"

#include <stdio.h>
#include <string.h>

typedef struct { int px, pw, pad, cov_w, cov_h, rx, rw, rh, pitch, tpx, spx, ppx; } now_geo_t;
static now_geo_t geo(void) {
    now_geo_t g;
    const ui_metrics_t *m = ui_m();
    int con = m->console;
    g.cov_w = con ? 204 : 180; g.cov_h = g.cov_w * 3 / 2; g.pad = con ? 20 : 16;
    g.px = 32; g.pw = g.cov_w + 2 * g.pad;
    g.rx = g.px + g.pw + (con ? 20 : 16); g.rw = SCREEN_W - 32 - g.rx;
    g.rh = con ? 96 : 64; g.pitch = g.rh + (con ? 8 : 4);
    g.tpx = con ? m->primary_px : 20; g.spx = con ? m->meta_px : 16; g.ppx = con ? m->secondary_px : 18;
    return g;
}

static int rows_fit(int y) { now_geo_t g = geo(); int n = (KB_CONTENT_H - 8 - y + (g.pitch - g.rh)) / g.pitch; return n < 1 ? 1 : n; }
int eb_now_rows(void) { return rows_fit(ui_console() ? KB_TABS_Y + ui_m()->tabs_h + 14 : 142); }

/* "Mira Okafor · EPUB · 2 h ago": the author, what kind of file it is and when it was last open. */
static void row_sub(const book_t *b, int book_idx, char *out, size_t cap) {
    char when[24] = "";
    time_t ts = eb_book_when(book_idx);
    if (ts > 0) recents_fmt_when(ts, when, sizeof(when));
    const char *who = eb_has_author(b) ? b->author : "";
    snprintf(out, cap, "%s%s%s%s%s", who, who[0] ? " \xC2\xB7 " : "", b->fmt, when[0] ? " \xC2\xB7 " : "", when);
}

static void panel(app_ctx_t *ctx, SDL_Renderer *r, const now_geo_t *g, const book_t *b, int book_idx, int y) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), tp = con ? 24 : 20, lh = tp + 6, sp = g->spx, x = g->px + g->pad, w = g->cov_w;
    int lines = kb_wrap(NULL, f, b->title, 0, 0, w, tp, lh, 3, FONT_BOLD, th->text);
    char st[32], when[24] = "", last[48] = "";
    eb_book_status(b, st, sizeof(st));
    time_t ts = eb_book_when(book_idx);
    if (ts > 0) { recents_fmt_when(ts, when, sizeof(when)); snprintf(last, sizeof(last), "Read %s", when); }
    int who = eb_has_author(b);
    int h = g->pad + g->cov_h + 14 + lines * lh + (who ? sp + 8 : 0) + 10 + sp + 14 + (last[0] ? sp + 10 : 0) + g->pad - 4;
    draw_rrect(r, g->px, y, g->pw, h, con ? 30 : KB_R_CELL, th->surface);
    eb_draw_cover(ctx, r, b, x, y + g->pad, g->cov_w, g->cov_h, 0);
    int ty = y + g->pad + g->cov_h + 14;
    kb_wrap(r, f, b->title, x, ty, w, tp, lh, 3, FONT_BOLD, th->text);
    ty += lines * lh;
    if (who) { font_draw_ellipsis(f, r, b->author, x, ty + 2, w, sp, FONT_MEDIUM, th->muted); ty += sp + 8; }
    ty += 10;
    font_draw_tnum(f, r, st, x, ty, sp, FONT_SEMIBOLD, th->text);
    kb_progress(r, th, x, ty + sp + 8, w, (double)b->cur_page / (b->total_pages > 0 ? b->total_pages : 1));
    if (last[0]) font_draw_ellipsis(f, r, last, x, ty + sp + 22, w, sp, FONT_MEDIUM, th->muted);
}

void eb_now_render(app_ctx_t *ctx, SDL_Renderer *r, const int *idxs, int cnt, int y) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    now_geo_t g = geo();
    int vis = rows_fit(y);
    static int first;
    ui_scroll_follow(&first, eb_sel, vis, cnt);
    eb_cover_size(g.cov_w);
    panel(ctx, r, &g, &eb_books[idxs[eb_sel]], idxs[eb_sel], y);
    for (int i = first; i < cnt && i < first + vis; ++i) {
        const book_t *b = &eb_books[idxs[i]];
        int ry = y + (i - first) * g.pitch, cy = ry + g.rh / 2, foc = i == eb_sel;
        kb_list_row(r, th, g.rx, ry, g.rw, g.rh, foc);
        char pc[16], sub[112];
        int p = eb_pct(b);
        snprintf(pc, sizeof(pc), "%d%%", p < 1 ? 1 : p > 99 ? 100 : p);
        row_sub(b, idxs[i], sub, sizeof(sub));
        int pad = ui_console() ? 28 : 20, pw = font_measure_tnum(f, "100%", g.ppx, FONT_SEMIBOLD), tw = g.rw - 2 * pad - pw - 20;
        int two = sub[0] != '\0', off = two ? (g.tpx + g.spx + 8) / 2 : g.tpx / 2;
        font_draw_ellipsis(f, r, b->title, g.rx + pad, cy - off, tw, g.tpx, FONT_SEMIBOLD, kb_row_fg(th, foc));
        if (two) font_draw_ellipsis(f, r, sub, g.rx + pad, cy - off + g.tpx + 8, tw, g.spx, FONT_MEDIUM, kb_row_muted(th, foc));
        font_draw_tnum_right(f, r, pc, g.rx + g.rw - pad, kb_ty(cy, g.ppx), g.ppx, FONT_SEMIBOLD, kb_row_muted(th, foc));
    }
}
