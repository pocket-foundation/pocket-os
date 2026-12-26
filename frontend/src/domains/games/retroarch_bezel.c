/* SPDX-License-Identifier: AGPL-3.0-only */
/* Handheld bezels: loading, the opening, the shadow (retroarch_bezel.h). */
#include "domains/games/retroarch_bezel.h"
#include "domains/games/retroarch_fx.h"
#include "core/fsx.h"
#include "core/pic_file.h"

#include <stdlib.h>
#include <string.h>

static char      g_name[24];
static int       g_has, g_tried, g_w, g_h;
static uint32_t *g_px;      /* colour already times its opacity; the top byte = how much of the game shows */
static int16_t  *g_clear;   /* per row: first and end of the run where the game shows untouched */
static SDL_Rect  g_open;

void ra_bezel_free(void) { free(g_px); free(g_clear); g_px = NULL; g_clear = NULL; g_tried = 0; }

void ra_bezel_system(const char *folder) {
    ra_bezel_free();
    str_copy(g_name, sizeof(g_name), folder ? folder : "");
    g_has = g_name[0] && pic_exists("bezels", g_name);
}
int ra_bezel_has(void) { return g_has; }

static void load(void) {
    g_tried = 1;
    unsigned char *img = pic_pixels("bezels", g_name, &g_w, &g_h);
    if (!img) return;
    g_px = malloc((size_t)g_w * (size_t)g_h * 4);
    g_clear = malloc((size_t)g_h * 2 * sizeof(int16_t));
    int x0 = g_w, y0 = g_h, x1 = 0, y1 = 0;
    for (int y = 0; g_px && g_clear && y < g_h; ++y) {
        int run = 0, best = 0, end = 0;
        for (int x = 0; x < g_w; ++x) {
            const unsigned char *s = img + ((size_t)y * (size_t)g_w + (size_t)x) * 4;
            unsigned a = s[3];
            g_px[(size_t)y * (size_t)g_w + (size_t)x] = (255u - a) << 24 | (s[0] * a / 255u) << 16 | (s[1] * a / 255u) << 8 | s[2] * a / 255u;
            run = a ? 0 : run + 1;
            if (run > best) { best = run; end = x + 1; }
            if (a == 255) continue;
            if (x < x0) x0 = x;
            if (x >= x1) x1 = x + 1;
            if (y < y0) y0 = y;
            y1 = y + 1;
        }
        g_clear[y * 2] = (int16_t)(end - best); g_clear[y * 2 + 1] = (int16_t)end;
    }
    free(img);
    g_open = (SDL_Rect){x0, y0, x1 - x0, y1 - y0};
    if (!g_px || !g_clear || g_open.w < g_w / 4 || g_open.h < g_h / 4) { ra_bezel_free(); g_tried = 1; }   /* no opening: not a bezel */
}

int ra_bezel_open(int w, int h, SDL_Rect *opening) {
    const ra_fx_cfg_t *fx = ra_fx_cfg();
    if (!g_has || !fx->bezel || fx->aspect == RA_ASPECT_4_3) return 0;
    if (!g_tried) load();
    if (!g_px || g_w != w || g_h != h) return 0;
    *opening = g_open;
    return 1;
}

static const uint32_t *line(int y) { return g_px + (size_t)y * (size_t)g_w; }

void ra_bezel_row(uint32_t *to, int y, int n) {
    const uint32_t *b = line(y);
    for (int x = 0; x < n; ++x) to[x] = b[x] | 0xFF000000u;
}

static void shade(uint32_t *p, const uint32_t *b, int n) {
    for (int i = 0; i < n; ++i) {   /* two colours at a time; the compiler makes it a vector loop */
        uint32_t k = b[i] >> 24, rb = ((p[i] & 0xFF00FFu) * k + 0x800080u) >> 8 & 0xFF00FFu, g = ((p[i] >> 8 & 0xFFu) * k + 0x80u) & 0xFF00u;
        p[i] = 0xFF000000u | ((rb | g) + (b[i] & 0xFFFFFFu));
    }
}

void ra_bezel_shade(uint32_t *px, int x, int y, int n) {
    int c0 = g_clear[y * 2], c1 = g_clear[y * 2 + 1], end = x + n;
    const uint32_t *b = line(y);
    if (c1 <= x || c0 >= end || c1 <= c0) { shade(px, b + x, n); return; }
    if (c0 > x) shade(px, b + x, c0 - x);
    if (c1 < end) shade(px + (c1 - x), b + c1, end - c1);
}
