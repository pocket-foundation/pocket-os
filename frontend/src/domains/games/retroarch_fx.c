/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_opt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static ra_fx_cfg_t g_cfg = {RA_SHADER_SHARP, RA_ASPECT_ORIG, 1, 0, 0, 0, 0};

ra_fx_cfg_t *ra_fx_cfg(void) { return &g_cfg; }
void ra_fx_reset_defaults(void) { g_cfg.shader = RA_SHADER_SHARP; g_cfg.aspect = RA_ASPECT_ORIG; g_cfg.ff_mult = 1; }

const char *ra_fx_shader_name(ra_shader_t s) {
    static const char *const n[RA_SHADER_COUNT] = {"Sharp", "LCD grid", "Scanlines", "Game Boy green", "Soft",
                                                     "Dot matrix", "RGB LCD", "Fine LCD", "Gentle LCD"};
    return (s >= 0 && s < RA_SHADER_COUNT) ? n[s] : n[0];
}
const char *ra_fx_shader_desc(ra_shader_t s) {
    static const char *const d[RA_SHADER_COUNT] = {
        "Square, sharp pixels, as the game drew them.",
        "A fine grid, like a handheld screen.",
        "Thin dark lines, like an old TV.",
        "Four shades of green, like the first Game Boy.",
        "Smooths the pixels a little.",
        "Round dots, like the first Game Boy's screen.",
        "Red, green and blue stripes, like a Game Boy Color.",
        "A light grid that keeps the colors bright.",
        "Clean pixels with a very faint grid. Easy on the eyes.",
    };
    return (s >= 0 && s < RA_SHADER_COUNT) ? d[s] : d[0];
}
const char *ra_fx_aspect_name(ra_aspect_t a) {
    static const char *const n[RA_ASPECT_COUNT] = {"Original", "Fill the screen", "Whole pixels"};
    return (a >= 0 && a < RA_ASPECT_COUNT) ? n[a] : n[0];
}
const char *ra_fx_aspect_desc(ra_aspect_t a) {
    static const char *const d[RA_ASPECT_COUNT] = {
        "The shape the console showed.",
        "Stretches the picture to the whole screen.",
        "Every pixel the same size. May leave a border.",
    };
    return (a >= 0 && a < RA_ASPECT_COUNT) ? d[a] : d[0];
}

/* Gambatte already gives game boy color games that screen's colors; the rgb lcd's grid takes
 * light away, so the front light moves up (the same response as the shader gbc-color.glsl). */
int ra_fx_has_res(void) { return !strncmp(ra_opt_core(), "melondsds", 9); }

const char *ra_fx_core_opt(const char *key) {
    if (!strcmp(key, "melonds_opengl_resolution")) return g_cfg.high ? "2" : "1";
    return g_cfg.shader == RA_SHADER_RGB && !strcmp(key, "gambatte_gbc_frontlight_position") ? "Above screen" : NULL;
}

static uint32_t dim_rgb(uint32_t p, unsigned num, unsigned den) {
    unsigned r = (((p >> 16) & 0xFFu) * num) / den;
    unsigned g = (((p >> 8)  & 0xFFu) * num) / den;
    unsigned b = ((p & 0xFFu)         * num) / den;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void ra_fx_row(const uint32_t *sr, uint32_t *dr, unsigned w, unsigned y, ra_shader_t s) {
    static const uint32_t dmg[4] = {0xFF0F380Fu, 0xFF306230u, 0xFF8BAC0Fu, 0xFF9BBC0Fu};
    if (s == RA_SHADER_DMG) {
        for (unsigned x = 0; x < w; ++x) {
            uint32_t p = sr[x];
            unsigned l = ((((p >> 16) & 0xFFu) * 30u) + (((p >> 8) & 0xFFu) * 59u) + ((p & 0xFFu) * 11u)) / 100u;
            dr[x] = dmg[l >> 6];
        }
    } else if (s == RA_SHADER_CRT && (y & 1u)) {
        for (unsigned x = 0; x < w; ++x) dr[x] = dim_rgb(sr[x], 72u, 100u);
    } else if (s == RA_SHADER_LCD) {
        for (unsigned x = 0; x < w; ++x) dr[x] = ((y | x) & 1u) ? dim_rgb(sr[x], 84u, 100u) : sr[x];
    } else {
        memcpy(dr, sr, (size_t)w * sizeof(uint32_t));
    }
}

void ra_fx_apply_pixels(const uint32_t *src, uint32_t *dst, unsigned w, unsigned h, ra_shader_t s) {
    if (!src || !dst || w == 0 || h == 0) return;
    for (unsigned y = 0; y < h; ++y) ra_fx_row(src + (size_t)y * w, dst + (size_t)y * w, w, y, s);
}

SDL_Rect ra_fx_calc_dst(int x, int y, int w, int h, unsigned fb_w, unsigned fb_h,
                        float native_ar, ra_aspect_t aspect) {
    int dw = w, dh = h;
    if (aspect == RA_ASPECT_INT && fb_w > 0 && fb_h > 0) {
        int sx = w / (int)fb_w, sy = h / (int)fb_h;
        int k = sx < sy ? sx : sy;
        if (k < 1) k = 1;
        dw = (int)fb_w * k; dh = (int)fb_h * k;
        if (dw > w) dw = w;
        if (dh > h) dh = h;
    } else {
        float ar = (aspect == RA_ASPECT_4_3) ? (4.0f / 3.0f)
                 : (native_ar > 0.1f ? native_ar : ((float)fb_w / (float)fb_h));
        dw = w; dh = (int)((float)w / ar + 0.5f);
        if (dh > h) { dh = h; dw = (int)((float)h * ar + 0.5f); }
    }
    return (SDL_Rect){x + (w - dw) / 2, y + (h - dh) / 2, dw, dh};
}
