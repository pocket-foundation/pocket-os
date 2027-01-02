/* SPDX-License-Identifier: AGPL-3.0-only */
/* Handheld looks and bezels in the pause drawer and on the desktop (retroarch_view.h). */
#include "domains/games/retroarch_view.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_bezel.h"
#include "domains/games/retroarch_duo.h"
#include "domains/games/retroarch_lcd.h"
#include "core/types.h"

#include <stdlib.h>
#include <string.h>

static SDL_Texture *g_tex;
static int          g_w, g_h;

void ra_view_free(void) { if (g_tex) SDL_DestroyTexture(g_tex); g_tex = NULL; g_w = g_h = 0; }

int ra_view_wanted(void) {
    SDL_Rect o;
    return ra_duo_on() || ra_lcd_is(ra_fx_cfg()->shader) || ra_bezel_open(SCREEN_W, SCREEN_H, &o);
}

/* Every output pixel is the mean of the area it covers (weights in 1/256 of a pixel). */
static void shrink(const uint32_t *s, int sw, int sh, uint32_t *d, int w, int h) {
    float *acc = malloc((size_t)w * 3 * sizeof(float));
    if (!acc) return;
    for (int y = 0; y < h; ++y) {
        float y0 = (float)y * (float)sh / (float)h, y1 = (float)(y + 1) * (float)sh / (float)h, area = (y1 - y0) * (float)sw / (float)w;
        memset(acc, 0, (size_t)w * 3 * sizeof(float));
        for (int sy = (int)y0; sy < sh && (float)sy < y1; ++sy) {
            float ky = SDL_min(y1, (float)(sy + 1)) - SDL_max(y0, (float)sy);
            const uint32_t *row = s + (size_t)sy * (size_t)sw;
            for (int x = 0; x < w; ++x) {
                float x0 = (float)x * (float)sw / (float)w, x1 = (float)(x + 1) * (float)sw / (float)w;
                for (int sx = (int)x0; sx < sw && (float)sx < x1; ++sx) {
                    float k = ky * (SDL_min(x1, (float)(sx + 1)) - SDL_max(x0, (float)sx));
                    for (int c = 0; c < 3; ++c) acc[x * 3 + c] += k * (float)((row[sx] >> (c * 8)) & 0xFF);
                }
            }
        }
        for (int x = 0; x < w; ++x) {
            uint32_t o = 0xFF000000u;
            for (int c = 0; c < 3; ++c) { float v = acc[x * 3 + c] / area + 0.5f; o |= (uint32_t)(v > 255 ? 255 : v) << (c * 8); }
            d[(size_t)y * (size_t)w + (size_t)x] = o;
        }
    }
    free(acc);
}

int ra_view_render(SDL_Renderer *r, SDL_Rect box, int dirty) {
    if (box.w <= 0 || box.h <= 0) return 0;
    if (ra_duo_on() && retroarch_duo_turn()) dirty = 1;
    if (!g_tex || g_w != box.w || g_h != box.h) {
        ra_view_free();
        g_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, box.w, box.h);
        g_w = box.w; g_h = box.h; dirty = 1;
        if (!g_tex) return 0;
    }
    if (dirty) {
        int same = box.w == SCREEN_W && box.h == SCREEN_H;
        uint32_t *full = malloc((size_t)SCREEN_W * SCREEN_H * 4), *px = same ? full : malloc((size_t)box.w * (size_t)box.h * 4);
        int ok = full && px && retroarch_paint(full, SCREEN_W, SCREEN_H);
        if (ok && !same) shrink(full, SCREEN_W, SCREEN_H, px, box.w, box.h);
        if (ok) SDL_UpdateTexture(g_tex, NULL, px, box.w * 4);
        if (!same) free(px);
        free(full);
        if (!ok) { ra_view_free(); return 0; }
    }
    SDL_RenderCopy(r, g_tex, NULL, &box);
    return 1;
}
