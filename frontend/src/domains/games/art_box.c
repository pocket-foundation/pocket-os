/* SPDX-License-Identifier: AGPL-3.0-only */
/* Two boxes of the cover screens: a picture with a note while it is missing, and
 * a question with two keys (art_priv.h). */
#include "domains/games/art_priv.h"
#include "core/dkit.h"
#include "core/kb_form.h"
#include "core/ui.h"

#include <string.h>

void art_draw_box(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h, SDL_Texture *t, const char *note) {
    const theme_t *th = app_theme(ctx);
    draw_rrect(r, x, y, w, h, 12, th->surface_2);
    if (t) {
        int tw = 0, tH = 0;
        SDL_QueryTexture(t, NULL, NULL, &tw, &tH);
        if (tw > 0 && tH > 0) {
            double sc = (double)w / tw < (double)h / tH ? (double)w / tw : (double)h / tH;
            int dw = (int)(tw * sc), dh = (int)(tH * sc);
            SDL_Rect d = {x + (w - dw) / 2, y + (h - dh) / 2, dw, dh};
            SDL_RenderCopy(r, t, NULL, &d);
        }
        return;
    }
    if (!note || !note[0]) return;
    font_ctx_t *f = app_font(ctx);
    int px = ui_meta_px();
    if (font_measure(f, note, px, FONT_MEDIUM) <= w - 24)
        font_draw_center(f, r, note, x + w / 2, kb_ty(y + h / 2, px), px, FONT_MEDIUM, th->muted);
    else
        font_draw_wrapped(f, r, note, x + 12, kb_ty(y + h / 2 - 11, px), w - 24, px, px + 6, FONT_MEDIUM, th->muted);
}

void art_dialog(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *body,
                const char *k0, kb_key_style_t s0, const char *k1, kb_key_style_t s1, int sel) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    if (ui_dots()) { dk_ask(&(dk_t){r, f, th}, title, body, k0, k1, sel, 0); return; }
    if (ui_console()) {   /* reading size: 760 wide, 40 px title, 24 px body, 84 px keys */
        const ui_metrics_t *m = ui_m();
        int x = 132, w = 760, bp = m->secondary_px, lh = bp + 10, kh = m->key_h;
        int lines = font_measure(f, body, bp, FONT_REGULAR) / (w - 104) + 1 + (strchr(body, '\n') ? 1 : 0);
        if (lines > 6) lines = 6;
        int h = 32 + m->title_px + 22 + lines * lh + 32 + kh + 32, y = (KB_CONTENT_H - h) / 2;
        kb_panel(r, th, x, y, w, h);
        font_draw_ellipsis(f, r, title, x + 32, y + 32, w - 64, m->title_px, FONT_SEMIBOLD, th->text);
        font_draw_wrapped(f, r, body, x + 32, y + 32 + m->title_px + 22, w - 64, bp, lh, FONT_REGULAR, th->text);
        int kw = 300, gap = 28, kx = x + w - 32 - 2 * kw - gap, ky = y + h - 32 - kh;
        SDL_Color a = kb_key(r, th, kx, ky, kw, kh, s0, sel == 0);
        font_draw_center(f, r, k0, kx + kw / 2, kb_ty(ky + kh / 2, m->key_px), m->key_px, FONT_SEMIBOLD, a);
        SDL_Color b = kb_key(r, th, kx + kw + gap, ky, kw, kh, s1, sel == 1);
        font_draw_center(f, r, k1, kx + kw + gap + kw / 2, kb_ty(ky + kh / 2, m->key_px), m->key_px, FONT_SEMIBOLD, b);
        return;
    }
    int x = 192, y = 214, w = 640, h = 340;
    kb_panel(r, th, x, y, w, h);
    font_draw_ellipsis(f, r, title, x + 32, kb_ty(y + 44, 24), w - 64, 24, FONT_SEMIBOLD, th->text);
    font_draw_wrapped(f, r, body, x + 32, y + 78, w - 64, 18, 26, FONT_REGULAR, th->text);
    int kw = 200, gap = 40, kx = x + (w - 2 * kw - gap) / 2, ky = y + h - 56 - 32;
    SDL_Color a = kb_key(r, th, kx, ky, kw, 56, s0, sel == 0);
    font_draw_center(f, r, k0, kx + kw / 2, kb_ty(ky + 28, 20), 20, FONT_SEMIBOLD, a);
    SDL_Color b = kb_key(r, th, kx + kw + gap, ky, kw, 56, s1, sel == 1);
    font_draw_center(f, r, k1, kx + kw + gap + kw / 2, kb_ty(ky + 28, 20), 20, FONT_SEMIBOLD, b);
}
