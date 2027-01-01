/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* A page of an open book in the new look: the reader's own paper with nothing on it but the text, the chapter and how
 * far it is; the line (title, place, keys) shows when a book opens and goes with the first key or after a few seconds,
 * because it lies over the last lines. The same line lies over comics and PDFs. */
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_doc.h"
#include "domains/ebook/ebook_menu_priv.h"
#include "domains/ebook/ebook_pages.h"
#include "core/dev_mode.h"
#include "core/kb.h"
#include "core/prefs.h"
#include "core/types.h"
#include "core/wake.h"

#include <stdio.h>
#include <string.h>

#define LINE_MS 6000
#define MARGIN  112
#define TEXT_Y  78
#define TEXT_H  612

static Uint32      g_until;
static SDL_TimerID g_timer;

void ebd_opened(void) {
    g_until = SDL_GetTicks() + LINE_MS;
    if (g_timer) SDL_RemoveTimer(g_timer);
    g_timer = ui_dots() ? SDL_AddTimer(LINE_MS + 20, wake_timer, NULL) : 0;   /* one wake-up to take the line away */
}

int ebd_line_on(int hints) { return hints && (dev_snapshot_active() || (Sint32)(g_until - SDL_GetTicks()) > 0); }

void ebd_hints(app_ctx_t *ctx, SDL_Renderer *r, const char *hints, const char *meta) {
    const theme_t *th = app_theme(ctx);
    int px = ui_m()->hint_meta_px, max_x = SCREEN_W - 32;
    draw_rect(r, 0, DK_BOT, SCREEN_W, SCREEN_H - DK_BOT, th->bg);
    if (meta && meta[0]) max_x -= font_draw_tnum_right(app_font(ctx), r, meta, SCREEN_W - 32, kb_ty(SCREEN_H - HINTBAR_H / 2, px), px, FONT_MEDIUM, th->muted) + 22;
    shell_draw_hints(ctx, r, 16, HINTS_Y, max_x, hints);
}

/* The tile with the title, what stands at its right and the place in the book. */
static void line(app_ctx_t *ctx, SDL_Renderer *r, int y, int rows, const char *right, double part) {
    dk_t k = ebd_kit(ctx, r);
    const char *title = eb_open_idx >= 0 && eb_open_idx < eb_book_cnt ? eb_books[eb_open_idx].title : "";
    int tp = ui_px(24), rp = ui_px(20), cy = y + 30, rw = font_measure_tnum(k.f, right, rp, FONT_MEDIUM);
    if (rw > 420) rw = 420;
    draw_rrect(r, 16, y, 992, DK_BOT - 10 - y, 22, k.th->surface);
    font_draw_ellipsis(k.f, r, title, 40, kb_ty(cy, tp), 944 - rw - 28, tp, FONT_SEMIBOLD, k.th->text);
    font_draw_tnum_right(k.f, r, right, 984, kb_ty(cy, rp), rp, FONT_MEDIUM, k.th->muted);
    dk_track(&k, 36, DK_BOT - 10 - 17 * rows - (rows > 1 ? 20 : 18), 56, rows, 17, part, 1);
}

void ebd_flag(const dk_t *k, SDL_Color c) { draw_rrect(k->r, 936, -10, 30, 62, 8, c); }

void ebd_page(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int hints) {
    static const int LINE_H[4] = {42, 48, 54, 60};
    dk_t k = ebd_kit(ctx, r);
    const sys_prefs_t *pf = prefs_get();
    SDL_Color bg, fg, mu;
    (void)b;
    eb_paper_colors(k.th, &bg, &fg, &mu);
    el_metrics_t m = {SCREEN_W - 2 * MARGIN, TEXT_H, prefs_reader_px(pf->reader_size), LINE_H[pf->reader_size & 3], pf->reader_serif ? 1 : 0};
    ed_layout(k.f, &m);
    if (eb_menu_is_open()) return;   /* a full page of its own */
    draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, bg);
    ed_draw(k.f, r, MARGIN, TEXT_Y, fg, mu);
    if (em_mark_here() >= 0) ebd_flag(&k, fg);
    const char *chap = ed_chapter_title();
    int pm = ed_permille(), px = ui_px(19) > 22 ? 22 : ui_px(19);
    char s[128];
    snprintf(s, sizeof(s), "%d%%", pm / 10);
    if (!ebd_line_on(hints)) {
        if (chap) font_draw_ellipsis(k.f, r, chap, MARGIN, kb_ty(736, px), 620, px, FONT_MEDIUM, mu);
        font_draw_tnum_right(k.f, r, s, SCREEN_W - MARGIN, kb_ty(736, px), px, FONT_MEDIUM, mu);
        return;
    }
    if (chap) snprintf(s, sizeof(s), "%.80s, %d%%", chap, pm / 10);
    line(ctx, r, 582, 2, s, pm / 1000.0);
    ebd_hints(ctx, r, "[Left/Right] Page  [L2/R2] Chapter  [X] Bookmark  [Y] Menu  [B] Back", NULL);
}

void ebd_strip_line(app_ctx_t *ctx, SDL_Renderer *r) {
    char s[40];
    int n = pd_pages(), p = pd_page() + 1;
    snprintf(s, sizeof(s), "%d of %d", p, n);
    line(ctx, r, 600, 1, s, n > 0 ? (double)p / n : 0);
    ebd_hints(ctx, r, "[Up/Down] Zoom  [L2/R2] Scroll  [A] Next screen  [X] Bookmark  [Y] Menu  [B] Back", NULL);
}

void ebd_cant(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *why) {
    dk_t k = ebd_kit(ctx, r);
    dk_empty(&k, (SDL_Rect){6, 6, 1012, 692}, "books", title, why);
}
