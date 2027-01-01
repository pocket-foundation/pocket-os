/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The reader's two tabs in the new look: reading now (one book large with its pages as a block of dots, the others
 * in a row under it) and the shelf (a wall of covers, the chosen book in the tile at the left). */
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_cover.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/motion.h"
#include "core/types.h"

#include <stdio.h>
#include <string.h>

/* "EPUB, read 2h ago" */
static void facts(const book_t *b, int idx, char *out, size_t cap) {
    char kind[8], when[40];
    ebd_kind(b, kind, sizeof(kind));
    ebd_when(idx, when, sizeof(when));
    snprintf(out, cap, "%s%s%s", kind, kind[0] && when[0] ? ", " : "", when);
}

static void percent(const book_t *b, char *out, size_t cap) {
    int p = eb_pct(b);
    snprintf(out, cap, "%d%%", ebd_pm(b) >= 995 ? 100 : b->cur_page > 0 && p < 1 ? 1 : p > 99 ? 99 : p);
}

static void now(const dk_t *k, const int *idxs, int cnt) {
    const book_t *b = &eb_books[idxs[eb_sel]];
    const theme_t *th = k->th;
    const dk_t dry = {NULL, k->f, th};
    char s[64];
    dk_tile(k, (SDL_Rect){6, 70, 1012, 502});
    ebd_cover(k, b, (SDL_Rect){28, 87, 312, 468}, DK_PIC_R, th->surface, 0);
    int big = dk_title(&dry, b->title, 0, 0, 610, 56, 54, 4, th->text) <= 130 ? 56 : 46;
    int y = 90 + dk_title(k, b->title, 378, 90, 610, big, 34, 3, th->text), ap = ui_px(24), fp = ui_px(21);
    if (eb_has_author(b)) font_draw_ellipsis(k->f, k->r, b->author, 380, kb_ty(y + 26, ap), 600, ap, FONT_SEMIBOLD, th->muted);
    ebd_field(k, 376, 330, 28, 8, 22, ebd_pm(b));
    facts(b, idxs[eb_sel], s, sizeof(s));
    font_draw_ellipsis(k->f, k->r, s, 380, kb_ty(538, fp), 420, fp, FONT_SEMIBOLD, th->muted);
    eb_book_status(b, s, sizeof(s));
    font_draw_tnum_right(k->f, k->r, s, 988, kb_ty(538, fp), fp, FONT_MEDIUM, th->text);

    static int first;
    ui_scroll_follow(&first, eb_sel, EBD_STRIP, cnt);
    for (int i = first; i < cnt && i < first + EBD_STRIP; ++i) {
        const book_t *o = &eb_books[idxs[i]];
        int x = 12 + (i - first) * 202, foc = kb_row_focused(i == eb_sel), np = ui_px(24), kp = ui_px(18), cy = 641;
        char kind[8];
        SDL_Color bg = foc ? th->inv_fill : th->surface;
        draw_rrect(k->r, x, 584, 192, 114, 18, bg);
        ebd_cover(k, o, (SDL_Rect){x + 10, 592, 65, 98}, 8, bg, 0);
        percent(o, s, sizeof(s));
        ebd_kind(o, kind, sizeof(kind));
        font_draw_tnum(k->f, k->r, s, x + 88, kb_ty(cy - 16, np), np, FONT_SEMIBOLD, foc ? th->inv_fg : th->text);
        font_draw_ellipsis(k->f, k->r, kind, x + 88, kb_ty(cy + 18, kp), 98, kp, FONT_MEDIUM, foc ? th->inv_muted : th->muted);
    }
}

/* The chosen book: cover, how far, title, author, and its pages as dots down to the foot. */
static void side(const dk_t *k, const book_t *b, int idx) {
    const theme_t *th = k->th;
    char s[64];
    int sp = ui_px(19), ap = ui_px(20), mp = ui_px(18), pm = ebd_pm(b);
    dk_tile(k, DK_SIDE);
    ebd_cover(k, b, (SDL_Rect){20, 82, 172, 258}, 12, th->surface, 0);
    percent(b, s, sizeof(s));
    float p = 4.4f;
    while (p > 2.6f && dots_text_w(s, p) > 98) p -= 0.2f;
    dots_text(k->r, s, 206, 90, p, th->text, DOTS_LEFT);
    kb_wrap(k->r, k->f, pm <= 0 ? "Not started" : pm >= 995 ? "Finished" : "read", 206, 90 + (int)(p * 12), 98, sp, sp * 120 / 100, 2, FONT_MEDIUM, th->muted);
    int y = 358 + dk_title(k, b->title, 22, 358, 276, 38, 26, 3, th->text) + 8;
    if (eb_has_author(b)) { font_draw_ellipsis(k->f, k->r, b->author, 22, y, 276, ap, FONT_MEDIUM, th->muted); y += ap + 14; }
    int foot = 698 - 22 - mp / 2;
    if (y < 520) y = 520;
    int rows = (int)((float)(foot - mp / 2 - 12 - y) / 17.4f);
    if (rows > 0) ebd_field(k, 18, y, 16, rows, 17.4f, pm);
    facts(b, idx, s, sizeof(s));
    font_draw_ellipsis(k->f, k->r, s, 22, kb_ty(foot, mp), 276, mp, FONT_MEDIUM, th->muted);
}

/* A title under its cover, centred, on two lines at most. */
static void caption(const dk_t *k, const char *s, int cx, int y, int w, int px, SDL_Color c) {
    char line[96];
    size_t cut = 0;
    if (font_measure(k->f, s, px, FONT_SEMIBOLD) > w)
        for (size_t i = 1; s[i] && i < sizeof(line); ++i) {
            if (s[i] != ' ') continue;
            snprintf(line, sizeof(line), "%.*s", (int)i, s);
            if (font_measure(k->f, line, px, FONT_SEMIBOLD) > w) break;
            cut = i;
        }
    if (cut) {
        snprintf(line, sizeof(line), "%.*s", (int)cut, s);
        font_draw_center(k->f, k->r, line, cx, y, px, FONT_SEMIBOLD, c);
        s += cut + 1;
        y += px * 124 / 100;
    }
    int tw = font_measure(k->f, s, px, FONT_SEMIBOLD);
    if (tw > w) tw = w;
    font_draw_ellipsis(k->f, k->r, s, cx - tw / 2, y, tw + 1, px, FONT_SEMIBOLD, c);
}

#define PITCH 302
static void wall(const dk_t *k, const int *idxs, int cnt) {
    const int cols = eb_cols(), sup = kb_focus_suppressed();
    static int first;
    static motion_t mo;
    ui_scroll_follow(&first, eb_sel / cols, 2, (cnt + cols - 1) / cols);
    int scroll = motion_follow(&mo, first * PITCH, MO_SCROLL), px = ui_px(17) > 18 ? 18 : ui_px(17);
    SDL_Rect clip = {320, 68, SCREEN_W - 320, DK_BOT - 68};
    SDL_RenderSetClipRect(k->r, &clip);
    for (int pass = 0; pass < 2; ++pass)   /* the chosen one last, over its neighbours */
        for (int i = 0; i < cnt; ++i) {
            int foc = i == eb_sel && !sup, x = 334 + (i % cols) * 168, y = 76 + (i / cols) * PITCH - scroll, m = foc ? 0 : 7;
            if (foc != pass || y + PITCH <= clip.y || y >= DK_BOT) continue;
            const book_t *b = &eb_books[idxs[i]];
            ebd_cover(k, b, (SDL_Rect){x + m, y + m, 152 - 2 * m, 228 - 2 * m}, 12, k->th->bg, !foc && !sup);
            if (foc) dk_bar(k, x, y + 231, 152);
            caption(k, b->title, x + 76, y + 242, 160, px, foc ? k->th->text : k->th->muted);
        }
    SDL_RenderSetClipRect(k->r, NULL);
}

void ebd_shelf(app_ctx_t *ctx, SDL_Renderer *r) {
    static const char *const names[EB_TAB_COUNT] = {"Reading now", "Shelf"};
    dk_t k = ebd_kit(ctx, r);
    if (eb_about_is_open()) { eb_about_render(ctx, r); return; }
    dk_tabs(&k, names, EB_TAB_COUNT, (int)eb_tab);
    int idxs[MAX_BOOKS], cnt = eb_tab_book_indices(idxs, MAX_BOOKS);
    if (cnt == 0) {
        SDL_Rect q = {6, 70, 1012, 628};
        if (eb_tab == EB_TAB_READING) dk_empty(&k, q, "books", "Nothing open", "A book you started waits here with its page.");
        else dk_empty(&k, q, "books", "No books yet", "Copy books and comics (EPUB, PDF, CBZ) to the books folder on SD1. The page you are on is kept for each of them.");
        return;
    }
    if (eb_sel >= cnt) eb_sel = cnt - 1;
    eb_cover_size(204);
    if (eb_tab == EB_TAB_READING) now(&k, idxs, cnt);
    else { side(&k, &eb_books[idxs[eb_sel]], idxs[eb_sel]); wall(&k, idxs, cnt); }
}
