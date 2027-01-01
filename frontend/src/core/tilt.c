/* SPDX-License-Identifier: AGPL-3.0-only */
/* Tilted pictures on top of one another (tilt.h). For every line of the page: where each picture begins and ends and
 * between which points it hides all below; then from the lowest up, only what is not hidden. */
#include "core/tilt.h"

#include <SDL.h>
#include <math.h>

#define MAX_T 24
#define HANDS 3       /* the calling thread and two helpers */

typedef struct { const tilt_t *t; float du, dv, hw, hh, rad, sx, c, s; int shade; } side_t;
typedef struct { int a, ia, ib, b; } span_t;   /* a..b touched, ia..ib fully covered */

static struct {
    uint32_t *out, ground;
    int       w, h, n;
    side_t    s[MAX_T];
} J;
static struct { SDL_Thread *thr[HANDS - 1]; SDL_sem *go[HANDS - 1], *done; int quit; } T;

/* How much of the pixel at (u, v) from the picture's centre it covers, 0..1. */
static float cover(const side_t *s, float u, float v) {
    float x = fabsf(u) - (s->hw - s->rad), y = fabsf(v) - (s->hh - s->rad), d;
    if (x > 0 && y > 0) d = sqrtf(x * x + y * y) - s->rad;
    else d = (x > y ? x : y) - s->rad;
    d = 0.5f - d;
    return d < 0 ? 0 : d > 1 ? 1 : d;
}

/* Keeps lo..hi where |p + k * q| <= lim. */
static void within(float p, float q, float lim, float *lo, float *hi) {
    if (fabsf(q) < 1e-6f) { if (fabsf(p) > lim) *hi = *lo - 1; return; }
    float a = (-lim - p) / q, b = (lim - p) / q;
    if (a > b) { float x = a; a = b; b = x; }
    if (a > *lo) *lo = a;
    if (b < *hi) *hi = b;
}

static span_t span(const side_t *s, int y) {
    float dy = (float)y + 0.5f - s->t->cy, dx = 0.5f - s->t->cx, u = dx * s->c + dy * s->s, v = dy * s->c - dx * s->s;
    float lo = 0, hi = (float)J.w - 1;
    span_t r = {0, 0, 0, 0};
    within(u, s->c, s->hw + 0.5f, &lo, &hi);
    within(v, -s->s, s->hh + 0.5f, &lo, &hi);
    if (hi < lo) return r;
    r.a = (int)ceilf(lo);
    r.b = (int)floorf(hi) + 1;
    if (r.b <= r.a) { r.b = r.a; return r; }
    r.ia = r.a; r.ib = r.b;
    while (r.ia < r.b && cover(s, u + (float)r.ia * s->c, v - (float)r.ia * s->s) < 1) ++r.ia;
    while (r.ib > r.ia && cover(s, u + (float)(r.ib - 1) * s->c, v - (float)(r.ib - 1) * s->s) < 1) --r.ib;
    return r;
}

static inline uint32_t mix(uint32_t p, uint32_t q, uint32_t k) {   /* k of 256 of q */
    uint32_t rb = ((p & 0xFF00FFu) * (256 - k) + (q & 0xFF00FFu) * k) >> 8 & 0xFF00FFu;
    uint32_t g = ((p & 0xFF00u) * (256 - k) + (q & 0xFF00u) * k) >> 8 & 0xFF00u;
    return 0xFF000000u | rb | g;
}

static inline uint32_t sample(const uint32_t *px, int w, int h, int32_t u, int32_t v) {   /* 16.16, from the centre of the first pixel */
    int x = u >> 16, y = v >> 16;
    uint32_t fx = (uint32_t)u >> 12 & 15, fy = (uint32_t)v >> 12 & 15;
    if (x < 0) { x = 0; fx = 0; }
    if (y < 0) { y = 0; fy = 0; }
    if (x > w - 2) { x = w - 2; fx = 15; }
    if (y > h - 2) { y = h - 2; fy = 15; }
    const uint32_t *p = px + (size_t)y * (size_t)w + x;
    uint32_t d = fx * fy, b = fx * 16 - d, c = fy * 16 - d, a = 256 - b - c - d;
    uint32_t rb = ((p[0] & 0xFF00FFu) * a + (p[1] & 0xFF00FFu) * b + (p[w] & 0xFF00FFu) * c + (p[w + 1] & 0xFF00FFu) * d) >> 8 & 0xFF00FFu;
    uint32_t g = ((p[0] & 0xFF00u) * a + (p[1] & 0xFF00u) * b + (p[w] & 0xFF00u) * c + (p[w + 1] & 0xFF00u) * d) >> 8 & 0xFF00u;
    return 0xFF000000u | rb | g;
}

static void paint(const side_t *s, const span_t *r, int y, int x0, int x1) {
    uint32_t *o = J.out + (size_t)y * (size_t)J.w;
    const tilt_t *t = s->t;
    float dy = (float)y + 0.5f - t->cy, dx = (float)x0 + 0.5f - t->cx, u = dx * s->c + dy * s->s, v = dy * s->c - dx * s->s;
    int32_t fu = (int32_t)((u / (t->scale * s->sx) + (float)t->w / 2 - 0.5f) * 65536), fv = (int32_t)((v / t->scale + (float)t->h / 2 - 0.5f) * 65536);
    const int32_t du = (int32_t)(s->du * 65536), dv = (int32_t)(s->dv * 65536);
    for (int x = x0; x < x1; ++x, fu += du, fv += dv) {
        uint32_t p = sample(t->px, t->w, t->h, fu, fv);
        if (s->shade) p = mix(p, J.ground, (uint32_t)s->shade);
        if (x < r->ia || x >= r->ib) p = mix(o[x], p, (uint32_t)(cover(s, u + (float)(x - x0) * s->c, v - (float)(x - x0) * s->s) * 256 + 0.5f));
        o[x] = p;
    }
}

static void lines(int y0, int y1) {
    for (int y = y0; y < y1; ++y) {
        span_t r[MAX_T];
        for (int i = 0; i < J.n; ++i) r[i] = span(&J.s[i], y);
        for (int i = -1; i < J.n; ++i) {   /* -1: the ground */
            int x = i < 0 ? 0 : r[i].a, end = i < 0 ? J.w : r[i].b;
            while (x < end) {
                int to = end, moved = 0;
                for (int k = i + 1; k < J.n; ++k) {
                    if (r[k].ib <= x || r[k].ia >= end) continue;
                    if (r[k].ia <= x) { x = r[k].ib; moved = 1; break; }   /* hidden: go on behind it */
                    if (r[k].ia < to) to = r[k].ia;
                }
                if (moved) continue;
                if (i < 0) for (uint32_t *o = J.out + (size_t)y * (size_t)J.w; x < to; ++x) o[x] = J.ground;
                else paint(&J.s[i], &r[i], y, x, to);
                x = to;
            }
        }
    }
}

static void part(int k) { lines(J.h * k / HANDS, J.h * (k + 1) / HANDS); }

static int helper(void *ud) {
    int k = (int)(intptr_t)ud;
    for (;;) {
        SDL_SemWait(T.go[k]);
        if (T.quit) return 0;
        part(k + 1);
        SDL_SemPost(T.done);
    }
}

void tilt_draw(uint32_t *out, int w, int h, uint32_t ground, const tilt_t *t, int n) {
    J.out = out; J.w = w; J.h = h; J.ground = ground | 0xFF000000u; J.n = 0;
    for (int i = 0; i < n && J.n < MAX_T; ++i) {
        if (!t[i].px || t[i].sx < 0.01f || t[i].scale < 0.01f || t[i].w < 2 || t[i].h < 2) continue;
        side_t *s = &J.s[J.n++];
        float a = t[i].deg * 3.14159265f / 180;
        *s = (side_t){.t = &t[i], .c = cosf(a), .s = sinf(a), .sx = t[i].sx};
        s->hw = (float)t[i].w / 2 * t[i].scale * t[i].sx;
        s->hh = (float)t[i].h / 2 * t[i].scale;
        s->rad = fminf((float)t[i].rad * t[i].scale, fminf(s->hw, s->hh));
        s->du = s->c / (t[i].scale * t[i].sx);
        s->dv = -s->s / t[i].scale;
        s->shade = (int)(fmaxf(0, fminf(1, t[i].shade)) * 256 + 0.5f);
    }
    if (!T.done) T.done = SDL_CreateSemaphore(0);
    int asked = 0;
    for (int k = 0; k < HANDS - 1; ++k) {
        if (!T.go[k]) T.go[k] = SDL_CreateSemaphore(0);
        if (!T.thr[k] && T.go[k] && T.done) T.thr[k] = SDL_CreateThreadWithStackSize(helper, "tilt", 128 * 1024, (void *)(intptr_t)k);
        if (T.thr[k]) { SDL_SemPost(T.go[k]); ++asked; }
        else part(k + 1);
    }
    part(0);
    while (asked-- > 0) SDL_SemWait(T.done);
}

void tilt_stop(void) {
    T.quit = 1;
    for (int k = 0; k < HANDS - 1; ++k) {
        if (T.thr[k]) { SDL_SemPost(T.go[k]); SDL_WaitThread(T.thr[k], NULL); T.thr[k] = NULL; }
        if (T.go[k]) { SDL_DestroySemaphore(T.go[k]); T.go[k] = NULL; }
    }
    if (T.done) { SDL_DestroySemaphore(T.done); T.done = NULL; }
    T.quit = 0;
}
