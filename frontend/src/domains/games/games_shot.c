/* SPDX-License-Identifier: AGPL-3.0-only */
/* Large pictures of auto saves (games_shot.h). */
#include "domains/games/games_shot.h"
#include "domains/games/games_thumbs.h"
#include "domains/games/retroarch.h"
#include "core/fun.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define HDR   16
#define MAX_SIDE 2048
#define SMALL (GTHUMB_W * GTHUMB_H * 2)

void games_shot_free(shot_t *s) { free(s->px); memset(s, 0, sizeof(*s)); }

static SDL_Renderer *g_r;
void games_shot_renderer(SDL_Renderer *r) { g_r = r; }

SDL_Texture *games_shot_texture(SDL_Renderer *r) {
    unsigned w, h; float ar;
    fun_target_t sv;
    if (!retroarch_peek_frame(&w, &h, &ar)) return NULL;
    SDL_Texture *t = fun_target_begin(r, SCREEN_W, SCREEN_H, (SDL_Color){0, 0, 0, 255}, &sv);
    if (!t) return NULL;
    retroarch_render(r, 0, 0, SCREEN_W, SCREEN_H);
    fun_target_end(r, &sv);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    return t;
}

int games_shot_lit(void) {
    unsigned w, h; float ar;
    const uint32_t *p = retroarch_peek_frame(&w, &h, &ar);
    unsigned lit = 0, all = 0;
    for (unsigned y = 1; p && y < h; y += 3)
        for (unsigned x = y % 3; x < w; x += 3, ++all) {
            uint32_t c = p[(size_t)y * w + x];
            lit += (c >> 16 & 255) > 24 || (c >> 8 & 255) > 24 || (c & 255) > 24;
        }
    return lit * 50 > all;   /* 2 %: a speck in a corner while it loads is still a black screen */
}

uint32_t *games_shot_screen(void) {
    SDL_Texture *t = g_r ? games_shot_texture(g_r) : NULL, *was = g_r ? SDL_GetRenderTarget(g_r) : NULL;
    uint32_t *px = t ? malloc((size_t)SCREEN_W * SCREEN_H * 4) : NULL;
    if (px && (SDL_SetRenderTarget(g_r, t) != 0 || SDL_RenderReadPixels(g_r, NULL, SDL_PIXELFORMAT_ARGB8888, px, SCREEN_W * 4) != 0)) { free(px); px = NULL; }
    if (t) { SDL_SetRenderTarget(g_r, was); SDL_DestroyTexture(t); }
    return px;
}

uint16_t *games_shot_pack(const uint32_t *screen, int w, int h) {
    size_t n = (size_t)w * (size_t)h;
    uint32_t *a = malloc(n * 4);
    uint16_t *o = malloc(n * 2);
    if (a && o) {
        games_shot_shrink(screen, SCREEN_W, SCREEN_H, a, w, h);
        for (size_t i = 0; i < n; ++i) o[i] = (uint16_t)((a[i] >> 19 & 31) << 11 | (a[i] >> 10 & 63) << 5 | (a[i] >> 3 & 31));
    } else { free(o); o = NULL; }
    free(a);
    return o;
}

/* Smaller, every pixel by the area it covers (a picked one would tear the lines of an LCD or TV look). */
void games_shot_shrink(const uint32_t *in, int iw, int ih, uint32_t *out, int w, int h) {
    uint32_t *row = malloc((size_t)iw * 3 * sizeof(*row));
    if (!row) { memset(out, 0, (size_t)w * (size_t)h * 4); return; }
    for (int y = 0; y < h; ++y) {
        int y0 = y * ih, y1 = y0 + ih;   /* in 1 / h of a line */
        memset(row, 0, (size_t)iw * 3 * sizeof(*row));
        for (int j = y0 / h; j * h < y1; ++j) {
            uint32_t k = (uint32_t)((((j + 1) * h < y1 ? (j + 1) * h : y1) - (j * h > y0 ? j * h : y0)) * 256 / ih);
            const uint32_t *p = in + (size_t)j * (size_t)iw;
            for (int x = 0; x < iw; ++x) { row[x * 3] += (p[x] >> 16 & 255) * k; row[x * 3 + 1] += (p[x] >> 8 & 255) * k; row[x * 3 + 2] += (p[x] & 255) * k; }
        }
        for (int x = 0; x < w; ++x) {
            int x0 = x * iw, x1 = x0 + iw;
            uint32_t c[3] = {0, 0, 0}, sum = 0;
            for (int i = x0 / w; i * w < x1; ++i) {
                uint32_t k = (uint32_t)((((i + 1) * w < x1 ? (i + 1) * w : x1) - (i * w > x0 ? i * w : x0)) * 256 / iw);
                sum += k;
                for (int q = 0; q < 3; ++q) c[q] += (row[i * 3 + q] >> 8) * k;
            }
            for (int q = 0; q < 3; ++q) { c[q] = c[q] / sum + 1; if (c[q] > 255) c[q] = 255; }
            out[(size_t)y * (size_t)w + (size_t)x] = 0xFF000000u | (c[0] > 1 ? c[0] : 0) << 16 | (c[1] > 1 ? c[1] : 0) << 8 | (c[2] > 1 ? c[2] : 0);
        }
    }
    free(row);
}

static void put(uint8_t *p, uint32_t v, int n) { for (int i = 0; i < n; ++i) p[i] = (uint8_t)(v >> 8 * i); }
static uint32_t get(const uint8_t *p, int n) { uint32_t v = 0; for (int i = 0; i < n; ++i) v |= (uint32_t)p[i] << 8 * i; return v; }

void *games_shot_join(const void *small, size_t n, const shot_t *s, size_t *out_n) {
    uLong raw = s->px ? (uLong)s->w * (uLong)s->h * 2 : 0;
    uLongf z = raw ? compressBound(raw) : 0;
    uint8_t *b = malloc(n + HDR + z);
    if (!b) return NULL;
    memcpy(b, small, n);
    *out_n = n;
    if (!raw || compress2(b + n + HDR, &z, (const Bytef *)s->px, raw, 1) != Z_OK) return b;
    uint8_t *h = b + n;
    memset(h, 0, HDR);
    memcpy(h, "PSTL", 4);
    put(h + 4, (uint32_t)s->w, 2); put(h + 6, (uint32_t)s->h, 2); put(h + 8, (uint32_t)z, 4); put(h + 12, (uint32_t)(s->aspect * 1000 + 0.5f), 2);
    *out_n = n + HDR + z;
    return b;
}

static int read_large(FILE *f, shot_t *s) {
    uint8_t h[HDR];
    if (fread(h, 1, HDR, f) != HDR || memcmp(h, "PSTL", 4)) return 0;
    int w = (int)get(h + 4, 2), t = (int)get(h + 6, 2);
    uLongf raw = (uLongf)w * (uLongf)t * 2;
    uint32_t z = get(h + 8, 4), ar = get(h + 12, 2);
    if (w < 1 || t < 1 || w > MAX_SIDE || t > MAX_SIDE || !z || z > compressBound(raw) || ar < 100) return 0;
    uint8_t *in = malloc(z);
    uint16_t *px = malloc(raw);
    uLongf got = raw;
    int ok = in && px && fread(in, 1, z, f) == z && uncompress((Bytef *)px, &got, in, z) == Z_OK && got == raw;
    free(in);
    if (!ok) { free(px); return 0; }
    *s = (shot_t){px, w, t, (float)ar / 1000};
    return 1;
}

int games_shot_read(const char *path, shot_t *s, int *small) {
    uint8_t h[HDR];
    memset(s, 0, sizeof(*s));
    *small = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint16_t *px = malloc(SMALL);
    int ok = px && fread(h, 1, HDR, f) == HDR && !memcmp(h, "PSTH", 4) && get(h + 4, 2) == GTHUMB_W && get(h + 6, 2) == GTHUMB_H &&
             fread(px, 1, SMALL, f) == SMALL;
    if (ok && read_large(f, s)) { fclose(f); free(px); return 1; }
    fclose(f);
    if (!ok) { free(px); return 0; }
    *s = (shot_t){px, GTHUMB_W, GTHUMB_H, (float)GTHUMB_W / GTHUMB_H};
    return *small = 1;
}

typedef struct { int a, b, k; } tap_t;   /* source pixels a and b, k / 256 of b */

static void taps(tap_t *t, int n, int src, int crisp) {
    float sc = (float)n / (float)src;
    for (int i = 0; i < n; ++i) {
        float u = ((float)i + 0.5f) / sc - 0.5f;
        int a = u < 0 ? -1 : (int)u;
        float f = u - (float)a;
        if (crisp && sc > 1) f = (f - 0.5f) * sc + 0.5f;
        if (f < 0) f = 0; else if (f > 1) f = 1;
        t[i] = (tap_t){a < 0 ? 0 : a, a + 1 < src ? a + 1 : src - 1, (int)(f * 256 + 0.5f)};
    }
}

/* Two pixels as 5-6-5 spread over 32 bits, so one multiply blends all three. */
static uint32_t spread(uint16_t c) { return (c | (uint32_t)c << 16) & 0x07E0F81Fu; }
static uint32_t blend(uint32_t a, uint32_t b, int k) { k >>= 3; return ((a * (uint32_t)(32 - k) + b * (uint32_t)k) >> 5) & 0x07E0F81Fu; }

void games_shot_fit(const shot_t *s, uint32_t *px, int w, int h, int crisp) {
    int dw = w, dh = (int)((float)w / s->aspect + 0.5f);
    if (dh > h) { dh = h; dw = (int)((float)h * s->aspect + 0.5f); }
    if (dw < 1) dw = 1; else if (dw > w) dw = w;
    if (dh < 1) dh = 1;
    int ox = (w - dw) / 2, oy = (h - dh) / 2;
    for (size_t i = 0; i < (size_t)w * (size_t)h; ++i) px[i] = 0xFF000000u;
    tap_t *t = malloc((size_t)(dw + dh) * sizeof(*t));
    if (!t) return;
    taps(t, dw, s->w, crisp);
    taps(t + dw, dh, s->h, crisp);
    for (int y = 0; y < dh; ++y) {
        const tap_t *v = &t[dw + y];
        const uint16_t *r0 = s->px + (size_t)v->a * (size_t)s->w, *r1 = s->px + (size_t)v->b * (size_t)s->w;
        uint32_t *o = px + (size_t)(oy + y) * (size_t)w + ox;
        for (int x = 0; x < dw; ++x) {
            const tap_t *q = &t[x];
            uint32_t c = blend(blend(spread(r0[q->a]), spread(r0[q->b]), q->k), blend(spread(r1[q->a]), spread(r1[q->b]), q->k), v->k);
            uint32_t r = c >> 11 & 31, g = c >> 21 & 63, b = c & 31;
            o[x] = 0xFF000000u | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
        }
    }
    free(t);
}
