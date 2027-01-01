/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Covers of the new look (whole on their mat, one texture per size, a plain one that names the book) and the page
 * about a book: what is known at the left, its cover and how far it is read at the right (ebook_dots.h). */
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_cover.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/recents.h"
#include "core/types.h"

#include <stdio.h>
#include <string.h>

int ebd_pm(const book_t *b) { return b->total_pages > 0 && b->cur_page > 0 ? b->cur_page * 1000 / b->total_pages : 0; }
void ebd_kind(const book_t *b, char *out, size_t cap) { kb_upper(out, cap, b->fmt); }

void ebd_when(int book_idx, char *out, size_t cap) {
    char w[24];
    time_t ts = eb_book_when(book_idx);
    out[0] = '\0';
    if (ts <= 0) return;
    recents_fmt_when(ts, w, sizeof(w));
    snprintf(out, cap, "read %s", w);
}

void ebd_field(const dk_t *k, int x, int y, int cols, int rows, float p, int pm) {
    int all = cols * rows, n = pm >= 995 ? all : pm <= 0 ? 0 : pm * all / 1000;
    if (pm > 0 && n < 1) n = 1;
    if (pm < 995 && n >= all) n = all - 1;
    dots_field(k->r, x, y, cols, rows, n, p, 0.76f, k->th->text, k->th->track);
}

/* No picture: a quiet cover with the title and the author, or a small book. */
static void plain(const dk_t *k, const book_t *b, SDL_Rect q) {
    draw_rect(k->r, q.x, q.y, q.w, q.h, k->th->surface_2);
    if (q.w < 120) { dots_pic(k->r, "book", q.x + q.w / 2, q.y + q.h / 2, (float)q.w / 26, k->th->muted, DOTS_CENTER); return; }
    int px = q.w / 9 < 17 ? 17 : q.w / 9, ap = q.w / 15 < 16 ? 16 : q.w / 15, pad = q.w / 12;
    kb_wrap(k->r, k->f, b->title, q.x + pad, q.y + pad, q.w - 2 * pad, px, px * 118 / 100, 6, FONT_SEMIBOLD, k->th->text);
    if (eb_has_author(b)) font_draw_ellipsis(k->f, k->r, b->author, q.x + pad, q.y + q.h - pad - ap, q.w - 2 * pad, ap, FONT_MEDIUM, k->th->muted);
}

void ebd_cover(const dk_t *k, const book_t *b, SDL_Rect q, int rad, SDL_Color around, int dim) {
    SDL_Texture *t = b->kind != BK_OTHER ? eb_cover_at(k->r, b->path, q.w) : NULL;
    if (t) {
        int w = q.w, h = q.h;
        SDL_QueryTexture(t, NULL, NULL, &w, &h);
        const int tw = w, th = h, near = (long)w * q.h * 100 > (long)h * q.w * 95 && (long)w * q.h * 95 < (long)h * q.w * 100;
        SDL_Rect from = {0, 0, tw, th};
        if ((long)w * q.h > (long)h * q.w) { h = (int)((long)h * q.w / w); w = q.w; } else { w = (int)((long)w * q.h / h); h = q.h; }
        if (near) {   /* almost the shape of the box: it fills it, a hair trimmed, and needs no mat */
            if ((long)tw * q.h > (long)th * q.w) from.w = (int)((long)th * q.w / q.h); else from.h = (int)((long)tw * q.h / q.w);
            from.x = (tw - from.w) / 2; from.y = (th - from.h) / 2;
            w = q.w; h = q.h;
        }
        if (w < q.w || h < q.h) draw_rect(k->r, q.x, q.y, q.w, q.h, k->th->surface_2);
        SDL_Rect to = {q.x + (q.w - w) / 2, q.y + (q.h - h) / 2, w, h};
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
        SDL_RenderCopy(k->r, t, &from, &to);
    } else if (b->kind != BK_OTHER && !eb_cover_known(b->path)) draw_rect(k->r, q.x, q.y, q.w, q.h, k->th->surface_2);   /* still coming */
    else plain(k, b, q);
    if (dim) {
        SDL_Color c = k->th->bg;
        SDL_SetRenderDrawBlendMode(k->r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(k->r, c.r, c.g, c.b, ui_light() ? 51 : 90);
        SDL_RenderFillRect(k->r, &q);
        SDL_SetRenderDrawBlendMode(k->r, SDL_BLENDMODE_NONE);
    }
    dots_round(k->r, q, rad, around);
}

void ebd_about(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, const ebd_fact_t *f, int n) {
    dk_t k = ebd_kit(ctx, r);
    int lp = ui_px(22), vp = ui_px(18), lh = vp * 130 / 100, x = 12, w = 622, vx = x + 18 + ui_px(150), vw = x + w - 18 - vx, extra = 0, lines[12];
    draw_rect(r, 0, 0, SCREEN_W, DK_BOT, k.th->bg);
    dk_head(&k, "About", NULL);
    for (int i = 0; i < n && i < 12; ++i) {
        lines[i] = f[i].lines > 1 ? kb_wrap(NULL, k.f, f[i].value, 0, 0, vw, vp, lh, f[i].lines, FONT_MEDIUM, k.th->text) : 1;
        extra += (lines[i] - 1) * lh;
    }
    int rh = n > 0 ? (DK_BOT - 12 - 84 - extra) / n : 62, y = 84;
    if (rh > 65) rh = 65;
    for (int i = 0; i < n && i < 12; ++i) {
        int h = rh + (lines[i] - 1) * lh, cy = y + rh / 2;
        dk_plate(&k, (SDL_Rect){x, y, w, h - 3}, x + 18, 0, i == n - 1);
        font_draw(k.f, r, f[i].label, x + 18, kb_ty(cy, lp), lp, FONT_SEMIBOLD, k.th->text);
        if (lines[i] > 1) kb_wrap(r, k.f, f[i].value, vx, kb_ty(cy, vp), vw, vp, lh, lines[i], FONT_MEDIUM, k.th->muted);
        else {
            int style = !strcmp(f[i].label, "Size") || !strcmp(f[i].label, "Bookmarks") ? FONT_MONO : FONT_MEDIUM, tw = font_measure(k.f, f[i].value, vp, style);
            if (tw > vw) tw = vw;
            font_draw_ellipsis(k.f, r, f[i].value, x + w - 18 - tw, kb_ty(cy, vp), tw + 1, vp, style, k.th->muted);
        }
        y += h;
    }
    dk_tile(&k, (SDL_Rect){646, 84, 372, 614});
    ebd_cover(&k, b, (SDL_Rect){692, 100, 280, 420}, DK_PIC_R, k.th->surface, 0);
    ebd_field(&k, 684, 541, 17, 8, 17.4f, ebd_pm(b));
}
