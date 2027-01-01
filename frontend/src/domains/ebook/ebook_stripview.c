/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Comic / PDF reading view (docs/ux/02 "Continuous scrolling"): keys and stick
 * to the strip (core/vscroll.h has the scroll keys), the page chip, the blocks
 * for pages on their way. Up/Down zoom in / out (held: repeats); past 100 % the
 * stick and Left / Right also move sideways; X bookmark; Y menu. Frames run only
 * while it moves. */
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_pages.h"
#include "domains/ebook/ebook_strip.h"
#include "core/kb.h"
#include "core/vscroll.h"
#include "core/wake.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHIP_MS    1500
#define SAVE_PX    (10L * SCREEN_H)

static struct {
    vscroll_t vs;
    Uint32    zoom_until;            /* the chip names the zoom */
    Uint32    chip_until, armed;     /* armed: the chip_until the timer runs for */
    long      since_save;
    SDL_TimerID timer;
} S;

static void show_chip(void) { S.chip_until = SDL_GetTicks() + CHIP_MS; }

void eb_strip_opened(void) {
    if (S.timer) SDL_RemoveTimer(S.timer);
    memset(&S, 0, sizeof(S));
    show_chip();
}

static void moved(int px) {
    if (!px) return;
    S.since_save += labs((long)px);
    show_chip();
}

void eb_strip_zoom(int d, int wrap) {
    int z = sv_zoom() + d;
    if (wrap) z = (z + SV_ZOOMS) % SV_ZOOMS;
    show_chip();   /* at either end too: it says why nothing moves */
    S.zoom_until = S.chip_until;
    if (z < 0 || z >= SV_ZOOMS) return;
    vs_stop(&S.vs);
    pd_set_zoom(z);
}

void eb_strip_action(app_ctx_t *ctx, input_action_t act) {
    int dir, wide = sv_width_px() > SCREEN_W;
    if (wide && (act == ACT_LEFT || act == ACT_RIGHT)) {
        vs_stop(&S.vs);
        moved(sv_pan(act == ACT_RIGHT ? SCREEN_W / 3 : -SCREEN_W / 3));
        return;
    }
    int k = vs_key(&S.vs, act, &dir);
    if (k) {
        S.zoom_until = 0;
        if (k == 2 && dir > 0 && sv_at_end()) shell_toast(ctx, pd_kind() == PD_PDF ? "End of the document" : "End of the comic", 0);
    } else if (act == ACT_UP || act == ACT_DOWN) eb_strip_zoom(act == ACT_UP ? 1 : -1, 0);
    else if (act == ACT_CTX) eb_toggle_mark(ctx);
    else if (act == ACT_SEC) { vs_stop(&S.vs); eb_menu_show(); }
}

/* One frame of movement; 1 while anything still moves. */
static int tick(int *hints) {
    int dx, dy, stick, busy = vs_tick(&S.vs, sv_width_px() > SCREEN_W, &dx, &dy, &stick);
    if (stick) *hints = 0;
    if (dx) moved(sv_pan(dx));
    if (dy) {
        int got = sv_scroll(dy);
        moved(got);
        if (got != dy) vs_blocked(&S.vs);   /* an edge, or a page on its way */
    }
    return busy;
}

static void chip(app_ctx_t *ctx, SDL_Renderer *r, int right, int bot) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    char t[48];
    int pct, tall, p = sv_centre(&pct, &tall);
    int n = snprintf(t, sizeof(t), "Page %d of %d", p + 1, pd_pages());
    if ((Sint32)(S.zoom_until - SDL_GetTicks()) > 0) snprintf(t, sizeof(t), "Zoom %d%%", sv_zoom_pct(sv_zoom()));
    else if (tall && n > 0 && n < 36) snprintf(t + n, sizeof(t) - (size_t)n, " \xC2\xB7 %d%%", pct);
    int c = ui_console(), px = ui_meta_px();
    int w = font_measure_tnum(f, t, px, FONT_MEDIUM) + (c ? 36 : 28), h = c ? 46 : 36, x = right - w, y = bot - h - 16;
    draw_rrect(r, x, y, w, h, c ? 16 : 12, ui_dots() ? th->surface : th->bg);
    font_draw_tnum(f, r, t, x + (c ? 18 : 14), kb_ty(y + h / 2, px), px, FONT_MEDIUM, th->text);
}

void eb_strip_render(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot, int *hints) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int menu = eb_menu_is_open(), busy = 0;
    if (menu || shell_overlay_modal(ctx)) vs_stop(&S.vs);   /* the pad belongs to what is on top */
    else busy = tick(hints);
    if (!busy && S.since_save > SAVE_PX) { S.since_save = 0; pd_save(); }   /* between moves, not during one */
    svd_render(r, top, bot - top, th->bg, th->surface);
    sv_vis_t v;
    int lp = ui_console() ? ui_m()->secondary_px : 20;
    for (int i = 0; sv_visible(i, &v); ++i) {
        if (v.st == SV_SHOWN) continue;
        int a = v.y < 0 ? 0 : v.y, b = v.y + v.h > bot - top ? bot - top : v.y + v.h;
        if (b - a < 3 * lp) continue;
        char t[40];
        snprintf(t, sizeof(t), v.st == SV_BROKEN ? "Can't show page %d" : "Loading page %d\xE2\x80\xA6", v.page + 1);
        font_draw_center(f, r, t, SCREEN_W / 2, kb_ty(top + (a + b) / 2, lp), lp, FONT_MEDIUM, th->muted);
    }
    if (menu) return;
    static const char *const keys[] = {"Up/Down", "L2/R2", "A", "X", "Y", "B"};
    static const char *const labs[] = {"Zoom", "Scroll", "Next screen", "Bookmark", "Menu", "Back"};
    int line = ui_dots() && ebd_line_on(*hints);
    if (ui_dots()) {
        dk_t k = ebd_kit(ctx, r);
        if (eb_page_marked()) { draw_rrect(r, 933, -10, 36, 65, 10, th->bg); ebd_flag(&k, th->inv_fill); }   /* a rim: pages are pale too */
        if (line) ebd_strip_line(ctx, r);
    } else if (*hints) eb_hint_band(ctx, r, bot, keys, labs, 6);
    Uint32 now = SDL_GetTicks();
    if ((Sint32)(S.chip_until - now) > 0) {
        if (!line) chip(ctx, r, SCREEN_W - 16, *hints && !ui_dots() ? bot - HINTBAR_H : bot);
        if (!busy && S.armed != S.chip_until) {   /* one wake-up to take it away */
            S.armed = S.chip_until;
            if (S.timer) SDL_RemoveTimer(S.timer);
            S.timer = SDL_AddTimer(S.chip_until - now + 20, wake_timer, NULL);
        }
    }
}
