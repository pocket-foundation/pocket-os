/* SPDX-License-Identifier: AGPL-3.0-only */
/* "Check the controls": the words in the middle, under the sticks and along the bottom (settings_check.h). */
#include "domains/settings/settings_check.h"
#include "core/dots.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

const SDL_Color CK_TEXT = {0xf6, 0xf6, 0xfa, 255}, CK_MUTED = {0xb9, 0xba, 0xc2, 255}, CK_DIM = {0x9a, 0x9b, 0xa4, 255},
                CK_CREAM = {0xeb, 0xe3, 0xd3, 255}, CK_YELLOW = {0xe0, 0xb0, 0x00, 255}, CK_INK = {0x22, 0x24, 0x2c, 255};
static const SDL_Color BODY = {0xcf, 0xd1, 0xda, 255}, BAR = {0x23, 0x25, 0x2f, 255}, KEY = {0x3a, 0x3e, 0x50, 255}, GREEN = {0x46, 0xa0, 0x40, 255},
                       GREEN_ON = {0x2f, 0x6d, 0x2b, 255}, GREY_ON = {0x5a, 0x5f, 0x78, 255}, DARK = {0x11, 0x12, 0x13, 255};

void ck_text(app_ctx_t *ctx, SDL_Renderer *r, const char *s, int x, int base, int px, int style, SDL_Color c, int align) {
    int y = base - (px * 987 + 500) / 1000;   /* kb_ty() of a line whose capitals stand on base */
    font_ctx_t *f = app_font(ctx);
    if (align < 0) font_draw(f, r, s, x, y, px, style, c);
    else if (align > 0) font_draw_right(f, r, s, x, y, px, style, c);
    else font_draw_center(f, r, s, x, y, px, style, c);
}

/* Breaks s into lines of at most w, a new one after each sentence; draws them when r is given. Returns how many. */
static int lines(app_ctx_t *ctx, SDL_Renderer *r, const char *s, int w, int px, int style, int cx, int base, int pitch, SDL_Color c) {
    char l[96] = "", word[48], t[160];
    int n = 0;
    while (*s) {
        size_t k = strcspn(s, " ");
        snprintf(word, sizeof(word), "%.*s", (int)k, s);
        s += k;
        while (*s == ' ') ++s;
        snprintf(t, sizeof(t), "%s%s%s", l, l[0] ? " " : "", word);
        if (l[0] && font_measure(app_font(ctx), t, px, style) > w) {
            if (r) ck_text(ctx, r, l, cx, base + n * pitch, px, style, c, 0);
            ++n;
            snprintf(l, sizeof(l), "%s", word);
        } else snprintf(l, sizeof(l), "%.95s", t);
        size_t e = strlen(word);
        if (!*s || (e && (word[e - 1] == '.' || word[e - 1] == '?'))) {
            if (r) ck_text(ctx, r, l, cx, base + n * pitch, px, style, c, 0);
            ++n;
            l[0] = '\0';
        }
    }
    return n;
}

static int para(app_ctx_t *ctx, SDL_Renderer *r, const char *s, int w, int px, int style, int base, int pitch, SDL_Color c) {
    int n = lines(ctx, NULL, s, w, px, style, 0, 0, 0, c);
    while (n > 1 && w > 120 && lines(ctx, NULL, s, w - 8, px, style, 0, 0, 0, c) == n) w -= 8;   /* lines of about the same length */
    return base + pitch * lines(ctx, r, s, w, px, style, 512, base, pitch, c);
}

static SDL_Color look(SDL_Color classic, SDL_Color dots) { return ui_dots() ? dots : classic; }

void ck_draw_mid(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c, const ck_msg_t *m) {
    char n[24];
    snprintf(n, sizeof(n), "%d", ck_count(c));
    const theme_t *th = app_theme(ctx);
    if (ui_dots()) dots_text(r, n, 512, 232, 8, th->text, DOTS_CENTER);
    else ck_text(ctx, r, n, 512, 300, 84, FONT_BOLD, CK_TEXT, 0);
    snprintf(n, sizeof(n), "of %d checked", CK_TOTAL);
    ck_text(ctx, r, n, 512, 332, 20, FONT_SEMIBOLD, look(CK_MUTED, th->muted), 0);
    int y = para(ctx, r, m->head, 262, 28, FONT_BOLD, 388, 34, m->warn ? look(CK_YELLOW, th->danger_ink) : look(CK_TEXT, th->text));
    para(ctx, r, m->body, 256, 20, FONT_MEDIUM, y - 2, 27, look(BODY, th->muted));
}

void ck_draw_verdict(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c, int right) {
    const theme_t *th = app_theme(ctx);
    char s[64];
    int k = ck_verdict(&c->s[right], s, sizeof(s));
    ck_text(ctx, r, s, right ? 792 : 232, 677, 20, FONT_SEMIBOLD, k == 2 ? look(CK_YELLOW, th->danger_ink) : k ? look(CK_TEXT, th->text) : look(CK_MUTED, th->muted), 0);
}

static int keycap(app_ctx_t *ctx, SDL_Renderer *r, const char *l, int x, SDL_Color bg, SDL_Color fg) {
    int w = font_measure(app_font(ctx), l, 20, FONT_BOLD) + 26;
    if (w < 42) w = 42;
    draw_rrect(r, x, 716, w, 42, 14, bg);
    ck_text(ctx, r, l, x + w / 2, 744, 20, FONT_BOLD, fg, 0);
    return w;
}

static void bar(SDL_Renderer *r, int x, int w, float p, SDL_Color bg, SDL_Color on) {   /* fills while the button is held */
    draw_rrect(r, x, 711, w, 52, 18, bg);
    if (p <= 0) return;
    SDL_Rect was, c = {x, 711, (int)((float)w * p), 52}, both = c;
    SDL_bool had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &was);
    if (had && !SDL_IntersectRect(&was, &c, &both)) return;
    SDL_RenderSetClipRect(r, &both);
    draw_rrect(r, x, 711, w, 52, 18, on);
    SDL_RenderSetClipRect(r, had ? &was : NULL);
}

static int wide(app_ctx_t *ctx, const char *s, int px, int style) { return font_measure(app_font(ctx), s, px, style); }

void ck_draw_foot(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) {
    static const char *const LEAVE[3] = {"Hold to leave", "Keep holding", "Let go to leave"}, *const CAL[3] = {"Hold to calibrate", "Keep holding", "Let go to calibrate"};
    const theme_t *th = app_theme(ctx);
    const SDL_Color text = look(CK_TEXT, th->text), key = look(KEY, th->surface_2), under = look(BAR, th->surface);
    int leave = c->hold == CK_B || c->hold == CK_HOME, cal = c->hold == CK_X, x = 30, b = !c->b[CK_B].stuck;   /* a stuck B can't be held: Home is the way out */
    int say = c->ready >= 0 ? 2 : 1, home = wide(ctx, "Home", 20, FONT_BOLD) + 26, tx = x + (b ? 42 + 8 + 28 : 0) + home + 12;
    int w = tx + wide(ctx, LEAVE[2], 20, FONT_SEMIBOLD) + 20 - 24;   /* room for the longest text: the bar keeps its width */
    bar(r, 24, w, leave ? c->hold_p : 0, under, look(GREEN_ON, DOTS_ON));
    if (b) {
        x += keycap(ctx, r, "B", x, look(GREEN, th->surface_2), look(DARK, th->text)) + 8;
        ck_text(ctx, r, "or", x, 744, 20, FONT_SEMIBOLD, leave ? text : look(CK_MUTED, th->muted), -1);
        x += 28;
    }
    keycap(ctx, r, "Home", x, key, text);
    ck_text(ctx, r, LEAVE[leave ? say : 0], tx, 744, 20, FONT_SEMIBOLD, text, -1);
    if (ck_stick_bad(c)) {
        x = 24 + w + 16;
        bar(r, x, 60 + wide(ctx, CAL[2], 20, FONT_SEMIBOLD) + 20, cal ? c->hold_p : 0, under, look(GREY_ON, DOTS_ON));
        keycap(ctx, r, "X", x + 6, key, text);
        ck_text(ctx, r, CAL[cal ? say : 0], x + 60, 744, 20, FONT_SEMIBOLD, text, -1);
    }
    ck_text(ctx, r, "Power isn't part of this", 1000, 744, 18, FONT_MEDIUM, look(CK_DIM, th->muted), 1);
}
