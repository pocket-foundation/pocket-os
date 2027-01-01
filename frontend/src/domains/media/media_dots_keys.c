/* SPDX-License-Identifier: AGPL-3.0-only */
/* The keys of both players in the new Console UI: one tile for each button with its letter and what it does now, the time
 * above them. Nothing takes focus. What each key does comes from media_pad.c, the same as in Classic UI. */
#include "domains/media/media_dots.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

void md_rew(const dk_t *k, int cx, int cy, float p, SDL_Color c) {
    static const char *const ROW[] = {
        "....#....#",
        "...##...##",
        "..###..###",
        ".####.####",
        "##########",
        ".####.####",
        "..###..###",
        "...##...##",
        "....#....#"};
    char key[24];
    int h = (int)(sizeof(ROW) / sizeof(ROW[0])), w = (int)strlen(ROW[0]);
    snprintf(key, sizeof(key), "mdrew%.1f", (double)p);
    if (!dots_have(k->r, key) && dots_open((int)((float)w * p) + 2, (int)((float)h * p) + 2)) {
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (ROW[y][x] == '#') dots_put(((float)x + 0.5f) * p, ((float)y + 0.5f) * p, p * 0.88f);
        dots_close(k->r, key);
    }
    dots_show(k->r, key, cx - (int)((float)w * p / 2), cy - (int)((float)h * p / 2), c);
}

void md_time(const dk_t *k, SDL_Rect q, const pad_t *p, float tp, float lp, int rows, SDL_Color tile) {
    int cy = q.y + q.h / 2, ty = cy - (int)(4.5f * tp), pad = 20;
    draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_R, tile);
    dots_text(k->r, p->pos, q.x + pad, ty, tp, k->th->text, DOTS_LEFT);
    dots_text(k->r, p->dur, q.x + q.w - pad, ty, tp, k->th->muted, DOTS_RIGHT);
    int a = dots_text_w(p->pos, tp), b = dots_text_w(p->dur, tp), wide = dots_text_w("00:00", tp);
    if (a < wide) a = wide;   /* the line does not jump when the minutes get longer */
    if (b < wide) b = wide;
    int x0 = q.x + pad + a + 24, x1 = q.x + q.w - pad - b - 24, cols = (int)((float)(x1 - x0) / lp);
    if (cols > 0) dk_track(k, x0 + (x1 - x0 - (int)((float)cols * lp)) / 2, cy - (int)((float)rows * lp / 2), cols, rows, lp, p->frac / 1000.0, p->frac >= 0);
}

typedef struct { pad_t p; SDL_Rect time; int is_music, idle, on[P_COUNT]; } keys_t;
typedef struct { int k, x, w; const char *chip, *pic; float p; } big_t;

static void big_key(const dk_t *k, const keys_t *s, const big_t *b, const char *label, int ox, int oy) {
    int lit = s->p.lit == b->k, quiet = s->p.k[b->k].quiet, ch = ui_m()->keycap_h, px = ui_px(20), tw, cw = kb_keychip(NULL, k->f, k->th, 0, 0, b->chip);
    SDL_Rect q = {b->x + ox, 454 + oy, b->w, 116};
    SDL_Color fg = lit ? k->th->inv_fg : quiet ? k->th->muted : k->th->text;
    draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_R, lit ? k->th->inv_fill : k->th->surface);
    int cx = q.x + q.w / 2, cy = q.y + 42;
    if (b->pic[0]) dots_pic(k->r, b->pic, cx, cy, b->p, fg, DOTS_CENTER); else md_rew(k, cx, cy, b->p, fg);
    while ((tw = font_measure(k->f, label, px, FONT_SEMIBOLD)) + cw + 8 > q.w - 12 && px > 16) --px;
    if (tw > q.w - 12 - cw - 8) tw = q.w - 12 - cw - 8;
    int x = cx - (cw + 8 + tw) / 2;
    kb_keychip(k->r, k->f, k->th, x, q.y + 91 - ch / 2, b->chip);
    font_draw_ellipsis(k->f, k->r, label, x + cw + 8, kb_ty(q.y + 91, px), tw + 1, px, FONT_SEMIBOLD, fg);
}

static void small_key(const dk_t *k, const keys_t *s, int key, const char *chip, const char *label, int i, int ox, int oy) {
    SDL_Rect q = {6 + i % 4 * 256 + ox, 582 + i / 4 * 64 + oy, 244, 52};
    int lit = s->p.lit == key, quiet = s->p.k[key].quiet, px = ui_px(21), cw = kb_keychip(NULL, k->f, k->th, 0, 0, chip), x = q.x + 10 + cw + 10, w = q.x + q.w - 10 - x;
    draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_R, lit ? k->th->inv_fill : s->on[key] ? DOTS_ON : k->th->surface);
    kb_keychip(k->r, k->f, k->th, q.x + 10, q.y + (q.h - ui_m()->keycap_h) / 2, chip);
    while (px > 16 && font_measure(k->f, label, px, FONT_SEMIBOLD) > w) --px;
    font_draw_ellipsis(k->f, k->r, label, x, kb_ty(q.y + q.h / 2, px), w, px, FONT_SEMIBOLD, lit ? k->th->inv_fg : quiet ? k->th->muted : k->th->text);
}

static void draw(const dk_t *k, int ox, int oy, const void *key, void *u) {
    const keys_t *s = key;
    const pad_t *p = &s->p;
    (void)u;
    if (s->time.h > 0) {
        SDL_Rect t = {s->time.x + ox, s->time.y + oy, s->time.w, s->time.h};
        if (s->time.h > 80) md_time(k, t, p, 4.4f, 13.4f, 3, k->th->surface); else md_time(k, t, p, 3.4f, 13.4f, 2, k->th->surface);
    }
    const char *a = p->k[P_A].label, *pic = s->idle ? "list" : strcmp(a, "Pause") == 0 ? "pause" : "play";
    const big_t big[5] = {{P_LEFT, 6, 116, "Left", "", 4.4f}, {P_L1, 134, 180, "L1", "prev", 5}, {P_A, 326, 372, "A", pic, 6.5f},
                          {P_R1, 710, 180, "R1", "next", 5}, {P_RIGHT, 902, 116, "Right", "ff", 4.4f}};
    for (int i = 0; i < 5; ++i) big_key(k, s, &big[i], big[i].k == P_LEFT || big[i].k == P_RIGHT ? "10 s" : p->k[big[i].k].label, ox, oy);
    char l2[24], r2[24], f1[64], f2[64], low[48];
    snprintf(l2, sizeof(l2), "%d s back", s->is_music ? 30 : 60);
    snprintf(r2, sizeof(r2), "%d s on", s->is_music ? 30 : 60);
    kb_lower(low, sizeof(low), p->k[P_F2].val);
    if (s->is_music) {
        snprintf(f1, sizeof(f1), "Shuffle%s", s->on[P_F1] ? " on" : "");
        snprintf(f2, sizeof(f2), "Repeat%s%s", s->on[P_F2] ? " " : "", s->on[P_F2] ? low : "");
    } else {
        snprintf(f1, sizeof(f1), "Speed %s", p->k[P_F1].val);
        snprintf(f2, sizeof(f2), "Aspect %s", low);
    }
    const struct { int k; const char *chip, *label; } small[8] = {
        {P_L2, "L2", l2}, {P_UP, "Up", p->k[P_UP].label}, {P_DOWN, "Down", p->k[P_DOWN].label}, {P_R2, "R2", r2},
        {P_F1, "F1", f1}, {P_F2, "F2", f2}, {P_X, "X", p->k[P_X].label}, {P_Y, "Y", p->k[P_Y].label}};
    for (int i = 0; i < 8; ++i) small_key(k, s, small[i].k, small[i].chip, small[i].label, i, ox, oy);
}

void md_keys(app_ctx_t *ctx, const dk_t *k, int is_music, int idle, const char *back, SDL_Rect time) {
    keys_t s;
    media_deck_item_t it[4];
    (void)ctx;
    memset(&s, 0, sizeof(s));   /* compared as bytes */
    s.p.lit = media_pad_lit(); s.p.swap = ui_swap_ab();
    s.time = time; s.is_music = is_music; s.idle = idle;
    media_pad_fill(&s.p, is_music, idle, 0, back);
    media_deck_items(is_music, it);
    if (!idle) {
        s.on[P_UP] = is_music ? it[0].on : !it[0].dim && strcmp(it[0].value, "Off") != 0;
        s.on[P_F1] = it[2].on;
        s.on[P_F2] = it[3].on;
    }
    int y = time.h > 0 ? time.y : 454;
    md_baked(k, MD_KEYS, (SDL_Rect){0, y, SCREEN_W, DK_BOT - y}, 0, &s, sizeof(s), draw, NULL);
}
