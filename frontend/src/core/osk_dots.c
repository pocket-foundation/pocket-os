/* SPDX-License-Identifier: AGPL-3.0-only */
/* The keyboard in the new look: a page with what is typed large on top, and the key grid under it (also alone, for Search). */
#include "core/osk_priv.h"
#include "core/dkit.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define KEYS_Y 448

static void one(const dk_t *k, int x, int y, int w, const char *label, const char *button, int on, int foc) {
    const theme_t *th = k->th;
    int f = kb_row_focused(foc), h = 58, cy = y + h / 2, px = button ? ui_px(20) : 28, cw = 0, tw;
    SDL_Color fg = f ? th->inv_fg : th->text;
    draw_rrect(k->r, x, y, w, h, 14, f ? th->inv_fill : on ? DOTS_ON : th->surface);
    if (!button) { font_draw_center(k->f, k->r, label, x + w / 2, kb_ty(cy, px), px, FONT_SEMIBOLD, fg); return; }
    if (button[0]) cw = kb_keychip(NULL, k->f, th, 0, 0, button) + 10;
    while ((tw = font_measure(k->f, label, px, FONT_SEMIBOLD)) + cw > w - 20 && px > 15) --px;
    if (tw + cw > w - 12) tw = w - 12 - cw;
    int tx = x + 14;
    if (cw) kb_keychip(k->r, k->f, th, tx, cy - ui_m()->keycap_h / 2, button);
    font_draw_ellipsis(k->f, k->r, label, tx + cw, kb_ty(cy, px), tw + 1, px, FONT_SEMIBOLD, fg);
}

void osk_draw_keys(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    osk_view_t v;
    osk_view(&v);
    for (int row = 0; row < 4; ++row) {
        int y = KEYS_Y + row * 64 + 3, n = osk_side_n(row), w = (372 - 6 * (n - 1)) / n;
        for (int c = 0; c < 10; ++c) {
            char l[2] = {osk_char(row, c), 0};
            one(&k, c * 64 + 3, y, 58, l, NULL, 0, v.r == row && v.c == c);
        }
        for (int i = 0; i < n; ++i) {
            const char *b = "", *l = osk_side(row, i, &b);
            one(&k, 646 + i * (w + 6), y, w, l, b, (row == 1 && i == 0 && v.shift) || (row == 2 && i == 0 && v.sym) || (row == 2 && i == 1 && v.reveal), v.r == row && v.c == 10 + i);
        }
    }
}

void osk_dots_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    const theme_t *th = k.th;
    osk_view_t v;
    char shown[384], s[40];
    int n = 0, px = 64, mp = ui_px(21);
    osk_view(&v);
    for (const char *p = osk_text(); *p; ++p) if (((unsigned char)*p & 0xC0) != 0x80) ++n;
    draw_rect(r, 0, 0, SCREEN_W, DK_BOT, th->bg);
    dk_tile(&k, (SDL_Rect){6, 6, 1012, 436});
    font_draw_ellipsis(k.f, r, v.title, 40, kb_ty(56, ui_px(26)), 940, ui_px(26), FONT_SEMIBOLD, th->muted);
    osk_shown(k.f, shown, sizeof(shown), 1 << 20, px);
    while (px > 36 && font_measure(k.f, shown, px, FONT_SEMIBOLD) > 930) px -= 4;
    osk_shown(k.f, shown, sizeof(shown), 930, px);
    int cy = v.password ? 180 : 206, x = 38;
    if (shown[0]) { font_draw(k.f, r, shown, x, kb_ty(cy, px), px, FONT_SEMIBOLD, th->text); x += font_measure(k.f, shown, px, FONT_SEMIBOLD) + 6; }
    else {
        int pp = ui_px(28), w = font_measure(k.f, v.place, pp, FONT_MEDIUM);
        while (pp > 18 && w > 920) w = font_measure(k.f, v.place, --pp, FONT_MEDIUM);
        font_draw_ellipsis(k.f, r, v.place, x + 18, kb_ty(cy, pp), 920, pp, FONT_MEDIUM, th->muted);
    }
    draw_rrect(r, x, cy - px * 45 / 100, 5, px * 9 / 10, 2, DOTS_LIVE);   /* where the next letter comes */
    if (v.password) dots_field(r, 34, 278, 24, 1, n > 24 ? 24 : n, 24, 0.78f, th->text, th->track);   /* a dot for each letter */
    if (n > 0) snprintf(s, sizeof(s), "%d letter%s", n, n == 1 ? "" : "s");
    else s[0] = '\0';
    font_draw(k.f, r, s, 40, kb_ty(v.password ? 338 : 330, mp), mp, FONT_MEDIUM, th->muted);
    font_draw_ellipsis(k.f, r, v.msg, 40, kb_ty(400, mp), 940, mp, FONT_MEDIUM, v.msg_err ? th->danger_ink : th->text);
    osk_draw_keys(ctx, r);
}
