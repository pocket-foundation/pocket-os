/* SPDX-License-Identifier: AGPL-3.0-only */
/* Illustrated empty states (core/fun.h): the four drawings of
 * docs/pocketos-v5-fun-mock.html (ILL) redrawn from flat shapes in theme
 * tints: an open crate with two notes, a sleeping wi-fi, an empty
 * cartridge, an empty frame. No characters, no logos. Coordinates are the
 * mock's viewBox (240 x 170; wifi 120 x 120) scaled to the box. */
#include "core/fun.h"
#include "core/draw.h"

#include <math.h>

typedef struct { SDL_Renderer *r; float x, y, s; } pen_t;

static float X(const pen_t *p, float v) { return p->x + v * p->s; }
static float Y(const pen_t *p, float v) { return p->y + v * p->s; }

static void rr(const pen_t *p, float x, float y, float w, float h, float rad, SDL_Color c) {
    draw_rrect(p->r, (int)(X(p, x) + 0.5f), (int)(Y(p, y) + 0.5f), (int)(w * p->s + 0.5f), (int)(h * p->s + 0.5f),
               (int)(rad * p->s + 0.5f), c);
}

static void disc(const pen_t *p, float cx, float cy, float rad, SDL_Color c) {
    draw_disc(p->r, (int)(X(p, cx) + 0.5f), (int)(Y(p, cy) + 0.5f), (int)(2 * rad * p->s + 0.5f), c);
}

static void tri(const pen_t *p, float x0, float y0, float x1, float y1, float x2, float y2, SDL_Color c) {
    draw_tri(p->r, X(p, x0), Y(p, y0), X(p, x1), Y(p, y1), X(p, x2), Y(p, y2), c);
}

/* Round-capped stroke of width t (viewBox units). */
static void line(const pen_t *p, float x0, float y0, float x1, float y1, float t, SDL_Color c) {
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len <= 0) return;
    float nx = -dy / len * t / 2, ny = dx / len * t / 2;
    tri(p, x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, c);
    tri(p, x0 + nx, y0 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
    disc(p, x0, y0, t / 2, c);
    disc(p, x1, y1, t / 2, c);
}

/* Arc (centre, radius) from angle a0 to a1 (radians), stroke t. */
static void arc(const pen_t *p, float cx, float cy, float rad, float a0, float a1, float t, SDL_Color c) {
    const int n = 10;
    for (int i = 0; i < n; ++i) {
        float u = a0 + (a1 - a0) * i / n, v = a0 + (a1 - a0) * (i + 1) / n;
        line(p, cx + rad * cosf(u), cy + rad * sinf(u), cx + rad * cosf(v), cy + rad * sinf(v), t, c);
    }
}

/* Four-point sparkle of radius s at (cx, cy). */
static void sparkle(const pen_t *p, float cx, float cy, float s, SDL_Color c) {
    float k = s * 0.3f;
    tri(p, cx, cy - s, cx + k, cy - k, cx - k, cy - k, c);
    tri(p, cx + s, cy, cx + k, cy + k, cx + k, cy - k, c);
    tri(p, cx, cy + s, cx - k, cy + k, cx + k, cy + k, c);
    tri(p, cx - s, cy, cx - k, cy - k, cx - k, cy + k, c);
    rr(p, cx - k, cy - k, 2 * k, 2 * k, 0, c);
}

static void ill_music(const pen_t *p, const theme_t *th) {
    const fun_fam_t *y = fun_fam(th, FAM_YELLOW), *g = fun_fam(th, FAM_GREEN);
    rr(p, 24, 152, 192, 10, 5, th->track);
    tri(p, 58, 84, 36, 60, 94, 60, y->tint); tri(p, 58, 84, 94, 60, 116, 84, y->tint);       /* flaps */
    tri(p, 182, 84, 204, 60, 146, 60, y->tint); tri(p, 182, 84, 146, 60, 124, 84, y->tint);
    rr(p, 58, 84, 124, 68, 10, y->deep);                                                  /* crate */
    rr(p, 98, 108, 44, 20, 7, th->surface);                                               /* label */
    disc(p, 100, 54, 9, th->text); line(p, 108, 54, 108, 22, 5, th->text); line(p, 108, 22, 120, 34, 5, th->text);
    disc(p, 140, 44, 8, th->text); disc(p, 166, 38, 8, th->text);
    line(p, 147, 44, 147, 16, 5, th->text); line(p, 147, 16, 173, 10, 5, th->text); line(p, 173, 10, 173, 38, 5, th->text);
    sparkle(p, 68, 34, 10, g->deep);
    sparkle(p, 192, 77, 7, g->deep);
}

static void ill_wifi(const pen_t *p, const theme_t *th) {
    disc(p, 60, 62, 54, fun_fam(th, FAM_RED)->deep);
    const float pi = 3.14159265f;
    arc(p, 60, 93.9f, 48, -pi + 0.785f, -0.785f, 8, th->text);      /* (26,60) .. (94,60) */
    arc(p, 60, 93.6f, 28, -pi + 0.795f, -0.795f, 8, th->text);      /* (40,74) .. (80,74) */
    disc(p, 60, 90, 7, th->text);
    line(p, 84, 20, 97, 20, 4, th->text); line(p, 97, 20, 84, 33, 4, th->text); line(p, 84, 33, 97, 33, 4, th->text);
    line(p, 102, 6, 111, 6, 4, th->text); line(p, 111, 6, 102, 15, 4, th->text); line(p, 102, 15, 111, 15, 4, th->text);
}

static void ill_games(const pen_t *p, const theme_t *th) {
    rr(p, 24, 152, 192, 10, 5, th->track);
    rr(p, 70, 22, 100, 130, 8, fun_fam(th, FAM_GREEN)->deep);
    rr(p, 70, 140, 100, 12, 0, fun_fam(th, FAM_GREEN)->deep);   /* square foot */
    rr(p, 86, 40, 68, 52, 8, th->surface);
    line(p, 96, 128, 144, 128, 6, th->text); line(p, 96, 140, 126, 140, 6, th->text);
    line(p, 120, 54, 120, 78, 5, th->muted); line(p, 108, 66, 132, 66, 5, th->muted);
    sparkle(p, 190, 50, 10, fun_fam(th, FAM_YELLOW)->deep);
}

static void ill_photos(const pen_t *p, const theme_t *th) {
    rr(p, 24, 152, 192, 10, 5, th->track);
    rr(p, 52, 30, 136, 110, 14, fun_fam(th, FAM_GREY)->deep);
    rr(p, 64, 42, 112, 86, 8, th->surface);
    SDL_Color m = fun_fam(th, FAM_GREEN)->tint;
    if (fun_contrast(m, th->surface) < 1.25f) m = fun_fam(th, FAM_GREEN)->deep;   /* keep the hills visible */
    tri(p, 70, 120, 100, 90, 122, 112, m); tri(p, 70, 120, 122, 112, 170, 120, m); tri(p, 122, 112, 138, 96, 170, 120, m);
    rr(p, 70, 120, 100, 8, 0, m);
    disc(p, 150, 66, 10, fun_fam(th, FAM_YELLOW)->deep);
}

int fun_ill_h(int kind, int w) { return kind == ILL_WIFI ? w : w * 170 / 240; }

void fun_ill(SDL_Renderer *r, const theme_t *th, int kind, int x, int y, int w) {
    pen_t p = {r, (float)x, (float)y, w / (kind == ILL_WIFI ? 120.0f : 240.0f)};
    switch (kind) {
    case ILL_MUSIC:  ill_music(&p, th); break;
    case ILL_WIFI:   ill_wifi(&p, th); break;
    case ILL_GAMES:  ill_games(&p, th); break;
    case ILL_PHOTOS: ill_photos(&p, th); break;
    default: break;
    }
}
