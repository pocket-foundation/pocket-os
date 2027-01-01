/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/kb_form.h"
#include "core/dkit.h"
#include "core/sprite.h"
#include <stdio.h>

void kb_list_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int focused) {
    if (ui_console()) kb_row(r, th, x, y, w, h, focused);
    else if (focused) kb_focus_row(r, th, x, y, w, h);
}

void kb_button(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h, int px,
               const kb_btn_t *b, int focused) {
    SDL_Color ink = kb_key(r, th, x, y, w, h, b->style, focused);
    int ty = kb_ty(y + h / 2, px);
    if (!b->icon) { font_draw_center(f, r, b->label, x + w / 2, ty, px, FONT_SEMIBOLD, ink); return; }
    int size = ui_console() ? 32 : 24, step = ui_console() ? 44 : 34;
    int lx = x + (w - font_measure(f, b->label, px, FONT_SEMIBOLD) - step) / 2;
    sprite_icon(r, b->icon - 1, size, lx + size / 2, y + h / 2, ink);
    font_draw(f, r, b->label, lx + step, ty, px, FONT_SEMIBOLD, ink);
}

void kb_buttons(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int h, int px, int gap,
                const kb_btn_t *b, int n, int sel) {
    for (int i = 0; i < n; ++i) {
        int w = font_measure(f, b[i].label, px, FONT_SEMIBOLD) + 64;
        if (w < 160) w = 160;
        kb_button(r, f, th, x, y, w, h, px, &b[i], i == sel);
        x += w + gap;
    }
}

void kb_buttons_fill(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h, int px,
                     const kb_btn_t *b, int n, int sel) {
    int kw = (w - (n - 1) * 16) / n;
    for (int i = 0; i < n; ++i) kb_button(r, f, th, x + i * (kw + 16), y, kw, h, px, &b[i], i == sel);
}

void kb_confirm(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, SDL_Rect b, const char *title, const char *body,
                const char *action, int sel) {
    if (ui_dots()) { dk_ask(&(dk_t){r, f, th}, title, body, "Cancel", action, sel, 1); return; }
    int con = ui_console(), kh = con ? ui_m()->key_h : 56, tp = con ? ui_m()->heading_px : 26, bp = ui_value_px();
    kb_panel(r, th, b.x, b.y, b.w, b.h);
    font_draw_ellipsis(f, r, title, b.x + 32, kb_ty(b.y + (con ? 58 : 50), tp), b.w - 64, tp, FONT_SEMIBOLD, th->text);
    font_draw_wrapped(f, r, body, b.x + 32, b.y + (con ? 100 : 84), b.w - 64, bp, bp + bp * 4 / 9, FONT_MEDIUM, th->muted);
    const kb_btn_t k[2] = {{"Cancel", KEY_ESC, 0}, {action, KEY_DNG, 0}};
    kb_buttons(r, f, th, b.x + 32, b.y + b.h - 32 - kh, kh, ui_label_px(), con ? 22 : 16, k, 2, sel);
}

int kb_wrap(SDL_Renderer *r, font_ctx_t *f, const char *text, int x, int y, int w, int px, int line_h, int max_lines,
            int style, SDL_Color c) {
    char line[256];
    int n = 0;
    const char *p = text;
    while (*p == ' ') ++p;
    while (*p && n < max_lines) {
        /* the longest run that ends where a line may break; a word wider than the box is cut by letter */
        const char *q = p, *fit = NULL, *hard = p;
        unsigned prev = 0;
        while (*q) {
            const char *at = q;
            unsigned cp = font_utf8_next(&q);
            int brk = at != p && (cp == ' ' || font_can_break(prev, cp));
            prev = cp;
            if (!brk && *q) continue;
            const char *end = brk ? at : q;
            snprintf(line, sizeof(line), "%.*s", (int)(end - p), p);
            if (font_measure(f, line, px, style) > w) break;
            fit = end;
            if (brk && !*q && cp != ' ') {   /* a last letter after a break */
                snprintf(line, sizeof(line), "%.*s", (int)(q - p), p);
                if (font_measure(f, line, px, style) <= w) fit = q;
            }
        }
        if (!fit) {
            while (*hard) {
                const char *nx = hard;
                font_utf8_next(&nx);
                snprintf(line, sizeof(line), "%.*s", (int)(nx - p), p);
                if (hard != p && font_measure(f, line, px, style) > w) break;
                hard = nx;
            }
            fit = hard;
        }
        const char *next = fit;
        while (*next == ' ') ++next;
        if (r && *next && n == max_lines - 1) font_draw_ellipsis(f, r, p, x, y + n * line_h, w, px, style, c);
        else if (r) {
            snprintf(line, sizeof(line), "%.*s", (int)(fit - p), p);
            font_draw(f, r, line, x, y + n * line_h, px, style, c);
        }
        ++n;
        p = next;
    }
    return n;
}
