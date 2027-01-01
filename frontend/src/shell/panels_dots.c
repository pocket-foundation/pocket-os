/* SPDX-License-Identifier: AGPL-3.0-only */
/* The shell's panels in the new look: the power dialog, the last apps, the question for the date, and the screen before it goes off. */
#include "shell/shell_dots.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/theme.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

static void veil(app_ctx_t *ctx, const dk_t *k) { kb_veil(k->r, k->th, 0, 0, SCREEN_W, ctx->fullscreen && !lock_active() ? SCREEN_H : DK_BOT); }

void pmenu_dots(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *body, const pm_key_t *key, int n, int sel, int foot) {
    dk_t k = {r, ctx->font, app_theme(ctx)}, dry = {NULL, ctx->font, app_theme(ctx)};
    const theme_t *th = k.th;
    const int x = 100, w = 824, pad = 36, th_h = 256;
    float p = 6;
    while (p > 3.6f && dots_text_w(title, p) > w - 2 * pad) p -= 0.2f;
    int head = 32 + (int)(p * 12) + 14, bh = dk_text(&dry, body, 0, 0, w - 2 * pad, 21, 4, FONT_MEDIUM, th->muted);
    int h = head + bh + 28 + th_h + 20 + (foot ? 62 : 0), y = ((foot ? SCREEN_H : DK_BOT) - h) / 2, ty = y + head + bh + 28;
    veil(ctx, &k);
    draw_rrect(r, x, y, w, h, 26, th->surface);
    dots_text(r, title, x + pad, y + 32, p, th->text, DOTS_LEFT);
    dk_text(&k, body, x + pad + 2, y + head, w - 2 * pad, 21, 4, FONT_MEDIUM, th->muted);
    int kw = (w - 40 - 8 * (n - 1)) / n;
    for (int i = 0; i < n; ++i) {
        SDL_Rect q = {x + 20 + i * (kw + 8), ty, kw, th_h};
        int on = i == sel, px = ui_px(23);
        SDL_Color c = on ? th->inv_fg : key[i].danger ? th->danger_ink : th->text;
        draw_rrect(r, q.x, q.y, q.w, q.h, DK_R, on ? th->inv_fill : th->surface_2);
        dots_pic(r, key[i].pic, q.x + q.w / 2, q.y + 100, 8, c, DOTS_CENTER);
        while (px > 16 && font_measure(k.f, key[i].label, px, FONT_SEMIBOLD) > q.w - 20) --px;
        font_draw_center(k.f, r, key[i].label, q.x + q.w / 2, kb_ty(q.y + 214, px), px, FONT_SEMIBOLD, c);
    }
    if (foot) shell_draw_hints(ctx, r, x + pad, y + h - 48, x + w - pad, pmenu_hint());
}

void switcher_dots(app_ctx_t *ctx, SDL_Renderer *r) {
    static const char *const pic[] = {"pad", "note", "tv", "book", "hill", "folder", "knobs", "find"};
    dk_t k = {r, ctx->font, app_theme(ctx)};
    const char *name;
    char sub[160];
    int n = 0, sel = 0, rh = ui_px(68), foot = ctx->fullscreen ? 60 : 0;
    while (switcher_row(n, &name, sub, sizeof(sub), &sel) >= 0) ++n;
    int h = 96 + n * (rh + 4) + 12 + foot, y = ((foot ? SCREEN_H : DK_BOT) - h) / 2;
    veil(ctx, &k);
    draw_rrect(r, 192, y, 640, h, 24, k.th->surface);
    dots_text(r, "Open", 226, y + 30, 5, k.th->text, DOTS_LEFT);
    for (int i = 0; i < n; ++i) {
        int app = switcher_row(i, &name, sub, sizeof(sub), &sel);
        dk_row(&k, (SDL_Rect){208, y + 96 + i * (rh + 4), 608, rh}, &(dk_row_t){.label = name, .value = sub, .pic = pic[app]}, i == sel, i == n - 1);
    }
    if (foot) shell_draw_hints(ctx, r, 226, y + h - 46, 812, switcher_hint());
}

void clock_prompt_dots(app_ctx_t *ctx, SDL_Renderer *r, const char *const *label, int first, int n, int sel) {
    dk_t k = {r, ctx->font, app_theme(ctx)};
    const theme_t *th = k.th;
    const char *body = first == 0 ? "The clock isn't set. With Wi-Fi it sets itself automatically, or do it by hand."
                                  : "The clock isn't set. Set the date and time, so that the history is in order.";
    veil(ctx, &k);
    draw_rrect(r, 130, 132, 764, 440, 26, th->surface);
    dots_text(r, "--:--", 168, 170, 9, th->text, DOTS_LEFT);
    dk_title(&k, "What time is it?", 168, 286, 690, 38, 28, 1, th->text);
    dk_text(&k, body, 168, 344, 690, 21, 3, FONT_MEDIUM, th->muted);
    int m = n - first, w = (724 - 12 * (m - 1)) / m;
    for (int i = 0; i < m; ++i) {
        int x = 150 + i * (w + 12), on = first + i == sel, px = ui_px(21);
        while (px > 16 && font_measure(k.f, label[first + i], px, FONT_SEMIBOLD) > w - 16) --px;
        draw_rrect(r, x, 472, w, 80, 18, on ? th->inv_fill : th->surface_2);
        font_draw_center(k.f, r, label[first + i], x + w / 2, kb_ty(512, px), px, FONT_SEMIBOLD, on ? th->inv_fg : th->text);
    }
}

void shell_power_dots(app_ctx_t *ctx, SDL_Renderer *r, const char *word, const char *sub) {
    const theme_t *th = app_theme(ctx);
    int px = ui_px(23);
    float p = 13;
    while (p > 6 && dots_text_w(word, p) > 900) p -= 0.5f;
    draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, th->bg);
    dots_text(r, word, SCREEN_W / 2, 300, p, th->text, DOTS_CENTER);
    font_draw_center(ctx->font, r, sub, SCREEN_W / 2, kb_ty(510, px), px, FONT_MEDIUM, th->muted);
}
