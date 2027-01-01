/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Comic / PDF reading level: the strip (ebook_stripview.c), the hint band until
 * the first button press, and the "can't open" state. */
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_pages.h"
#include "core/empty_state.h"
#include "core/kb.h"

static int g_hints = 1;

void eb_pages_opened(void) { g_hints = 1; ebd_opened(); eb_strip_opened(); }

void eb_pages_action(app_ctx_t *ctx, input_action_t act) {
    g_hints = 0;
    if (pd_is_open()) eb_strip_action(ctx, act);
}

void eb_hint_band(app_ctx_t *ctx, SDL_Renderer *r, int bot, const char *const keys[], const char *const labs[], int n) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    draw_rect(r, 0, bot - HINTBAR_H, SCREEN_W, HINTBAR_H, th->bg);
    const ui_metrics_t *m = ui_m();
    int hx = 32, lp = m->console ? m->hint_px : 18, ky = m->console ? bot - HINTBAR_H + (HINTBAR_H - m->keycap_h) / 2 : bot - HINTBAR_H + 13;
    for (int i = 0; i < n; ++i) {
        hx += kb_keychip(r, f, th, hx, ky, keys[i]) + 10;
        font_draw(f, r, labs[i], hx, kb_ty(bot - HINTBAR_H / 2, lp), lp, FONT_MEDIUM, th->text);
        hx += font_measure(f, labs[i], lp, FONT_MEDIUM) + (m->console ? 20 : 24);
    }
}

void eb_pages_render(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int top, int bot) {
    (void)b;
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    if (eb_open_failed || !pd_is_open()) {
        empty_state_t es = {PH_BOOK, "Can't open this book",
            eb_open_reason(), NULL, "[B] Shelf"};
        empty_state_render(r, f, th, 0, top, SCREEN_W, bot - top, &es);
        return;
    }
    pd_pump(bot - top);
    eb_strip_render(ctx, r, top, bot, &g_hints);
    eb_menu_render(ctx, r, top, bot);
}
