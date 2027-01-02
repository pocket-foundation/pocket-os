/* SPDX-License-Identifier: AGPL-3.0-only */
/* Console ui games catalog look: system table, patterned mats, cover art
 * (games_look.h; whole picture boxes: games_cell.h). Mats are computed on the CPU once per (size, colours,
 * pattern) into an opaque texture, then copied: patterns are far too slow as
 * per-frame blits on the A133P's software renderer. */
#include "domains/games/games_look.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_wall.h"
#include "core/draw.h"
#include "core/fun.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Colour family, pattern and box shape per system folder (docs/ux/02 §1.1b).
 * Shapes: ports 4:3 (their screenshots), wide 1.4:1 (snes boxes), tall 0.7:1 (mega drive / nes boxes, arcade
 * flyers), square (handheld boxes, cd jewel cases), slim 0.57:1 (psp cases). */
static const struct { const char *folder; signed char fam, pat; short ratio; } LOOK[] = {
    {"gba", FAM_GREEN, GPAT_STRIPES, 100}, {"gbc", FAM_YELLOW, GPAT_DOTS, 100}, {"gb", FAM_GREY, GPAT_STRIPES, 100},
    {"nes", FAM_RED, GPAT_DOTS, 70}, {"fds", FAM_YELLOW, GPAT_STRIPES, 70},
    {"snes", FAM_GREY, GPAT_DOTS, 140}, {"n64", FAM_GREEN, GPAT_DOTS, 140},
    {"mastersystem", FAM_RED, GPAT_STRIPES, 70}, {"sg-1000", FAM_GREY, GPAT_DOTS, 70},
    {"megadrive", FAM_BLUE, GPAT_STRIPES, 70}, {"genesis", FAM_BLUE, GPAT_STRIPES, 70},
    {"gamegear", FAM_BLUE, GPAT_DOTS, 100}, {"sega32x", FAM_YELLOW, GPAT_DOTS, 70},
    {"segacd", FAM_GREY, GPAT_STRIPES, 100}, {"pcengine", FAM_RED, GPAT_DOTS, 70},
    {"pcenginecd", FAM_RED, GPAT_STRIPES, 100}, {"psx", FAM_GREY, GPAT_STRIPES, 100},
    {"ngp", FAM_GREEN, GPAT_DOTS, 100}, {"ngpc", FAM_YELLOW, GPAT_STRIPES, 100},
    {"wonderswan", FAM_GREY, GPAT_DOTS, 100}, {"wonderswancolor", FAM_BLUE, GPAT_DOTS, 100},
    {"atari2600", FAM_RED, GPAT_STRIPES, 70}, {"atari7800", FAM_GREY, GPAT_DOTS, 70},
    {"atarilynx", FAM_YELLOW, GPAT_STRIPES, 100}, {"psp", FAM_BLUE, GPAT_DOTS, 57}, {"dreamcast", FAM_BLUE, GPAT_STRIPES, 100},
    {"saturn", FAM_BLUE, GPAT_DOTS, 70}, {"nds", FAM_GREY, GPAT_DOTS, 110},
    {"arcade", FAM_RED, GPAT_DOTS, 70}, {"mame", FAM_GREY, GPAT_STRIPES, 70}, {"fbneo", FAM_RED, GPAT_STRIPES, 70},
    {"neogeo", FAM_BLUE, GPAT_STRIPES, 70}, {"cps1", FAM_GREEN, GPAT_STRIPES, 70},
    {"cps2", FAM_BLUE, GPAT_DOTS, 70}, {"cps3", FAM_GREY, GPAT_DOTS, 70},
    {"pico8", FAM_RED, GPAT_DOTS, 78}, {"ports", FAM_GREY, GPAT_DOTS, 133},
};
#define NLOOK ((int)(sizeof(LOOK) / sizeof(LOOK[0])))

static SDL_Color mixc(SDL_Color a, SDL_Color b, float t) {
    SDL_Color c = {(Uint8)(a.r + (b.r - a.r) * t + 0.5f), (Uint8)(a.g + (b.g - a.g) * t + 0.5f),
                   (Uint8)(a.b + (b.b - a.b) * t + 0.5f), 255};
    return c;
}

static int look_of(int con) {
    if (con < 0 || con >= GAMES_CON_COUNT) return -1;
    const char *f = games_lib_console(con)->folder;
    for (int i = 0; i < NLOOK; ++i) if (strcmp(LOOK[i].folder, f) == 0) return i;
    return -1;
}

int glook_fam(int con) {
    if (con == WALL_TAB_FAV) return FAM_RED;
    int i = look_of(con);
    return i < 0 ? FAM_GREY : LOOK[i].fam;
}

SDL_Color glook_plain(const theme_t *th) {
    SDL_Color c = mixc(th->bg, th->surface, th->surface.a / 255.0f);
    c.a = 255;
    return c;
}

int glook_pat(int con) {
    int i = look_of(con);
    return i < 0 ? GPAT_DOTS : LOOK[i].pat;
}

int glook_ratio(int con) {
    int i = look_of(con);
    return i < 0 ? 100 : LOOK[i].ratio;
}

SDL_Color glook_ink(const theme_t *th, int fam) {
    switch (fam) {
    case FAM_GREEN:  return th->esc_ink;
    case FAM_RED:    return th->danger_ink;
    case FAM_BLUE:   return th->fam_blue.a ? mixc(th->fam_blue, th->text, 0.15f) : th->accent_ink;
    case FAM_YELLOW: return mixc(th->play, th->text, 0.45f);
    default:         return th->muted;
    }
}

SDL_Color glook_pat_ink(const theme_t *th, int ink_pct) {
    SDL_Color c = th->text;
    c.a = (Uint8)(ink_pct * 255 / 100);
    return c;
}

Uint32 glook_hash(const char *s, Uint32 seed) {
    Uint32 h = 2166136261u ^ seed;
    for (; s && *s; ++s) h = (h ^ (unsigned char)*s) * 16777619u;
    return h;
}

/* ---- mats ---- */

/* Pattern coverage 0..1 at pixel (x, y), 2 x 2 supersampled (the mock's CSS:
 * 16 px dots r 2, 135 deg 8 / 8 px stripes, 12 px checks). */
static float pat_cov(int pat, int x, int y) {
    float s = 0;
    for (int k = 0; k < 4; ++k) {
        float u = x + 0.25f + 0.5f * (k & 1), v = y + 0.25f + 0.5f * (k >> 1);
        if (pat == GPAT_DOTS) {
            float dx = fmodf(u, 16.0f) - 8.0f, dy = fmodf(v, 16.0f) - 8.0f, d = sqrtf(dx * dx + dy * dy);
            s += d <= 2.0f ? 1.0f : d >= 2.5f ? 0.0f : (2.5f - d) * 2.0f;
        } else if (pat == GPAT_STRIPES) {
            s += fmodf((u + v) * 0.70710678f, 16.0f) < 8.0f;
        } else if (pat == GPAT_CHECKS) {
            s += (((int)(u / 12.0f) + (int)(v / 12.0f)) & 1) == 0;
        }
    }
    return s * 0.25f;
}

/* Coverage of a rounded rect (0, 0, w, h, rad) at pixel (x, y). */
float glook_cov(int x, int y, int w, int h, int rad) {
    float px = x + 0.5f, py = y + 0.5f, cx = px, cy = py;
    if (px < rad) cx = (float)rad; else if (px > w - rad) cx = (float)(w - rad); else return 1.0f;
    if (py < rad) cy = (float)rad; else if (py > h - rad) cy = (float)(h - rad); else return 1.0f;
    float d = sqrtf((px - cx) * (px - cx) + (py - cy) * (py - cy)) - rad;
    return d <= -0.5f ? 1.0f : d >= 0.5f ? 0.0f : 0.5f - d;
}

#define MAT_N 32
typedef struct { int w, h, rad, pat; SDL_Color fill, ink, out; SDL_Texture *t; Uint32 used; } mat_t;
static mat_t         g_mat[MAT_N];
static SDL_Renderer *g_mat_r;
static Uint32        g_tick;

static int same(SDL_Color a, SDL_Color b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }

static SDL_Texture *bake_mat(SDL_Renderer *r, int w, int h, int rad, SDL_Color fill, int pat, SDL_Color ink,
                             SDL_Color out) {
    Uint32 *px = malloc((size_t)w * h * 4);
    if (!px) return NULL;
    float ia = ink.a / 255.0f;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            SDL_Color c = fill;
            float pc = ia > 0 ? pat_cov(pat, x, y) * ia : 0;
            if (pc > 0) c = mixc(c, ink, pc);
            float cv = glook_cov(x, y, w, h, rad);
            Uint32 a = 255;
            if (cv < 1.0f) { if (out.a) c = mixc(out, c, cv); else a = (Uint32)(cv * 255.0f + 0.5f); }
            px[(size_t)y * w + x] = (a << 24) | ((Uint32)c.r << 16) | ((Uint32)c.g << 8) | c.b;
        }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) {   /* outside.a == 0: transparent corners (tilted bakes), else opaque */
        SDL_UpdateTexture(t, NULL, px, w * 4);
        SDL_SetTextureBlendMode(t, out.a ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    }
    free(px);
    return t;
}

void glook_mat(SDL_Renderer *r, int x, int y, int w, int h, int rad, SDL_Color fill, int pat, SDL_Color ink,
               SDL_Color outside) {
    if (w <= 0 || h <= 0) return;
    fill.a = 255;
    if (g_mat_r != r) { memset(g_mat, 0, sizeof(g_mat)); g_mat_r = r; }
    int hit = -1, old = 0;
    for (int i = 0; i < MAT_N; ++i) {
        mat_t *m = &g_mat[i];
        if (m->t && m->w == w && m->h == h && m->rad == rad && m->pat == pat && same(m->fill, fill) &&
            same(m->ink, ink) && same(m->out, outside)) { hit = i; break; }
        if (m->used < g_mat[old].used) old = i;
    }
    if (hit < 0) {
        SDL_Texture *t = bake_mat(r, w, h, rad, fill, pat, ink, outside);
        if (!t) { draw_rrect(r, x, y, w, h, rad, fill); return; }
        if (g_mat[old].t) SDL_DestroyTexture(g_mat[old].t);
        g_mat[old] = (mat_t){w, h, rad, pat, fill, ink, outside, t, 0};
        hit = old;
    }
    g_mat[hit].used = ++g_tick;
    SDL_Rect d = {x, y, w, h};
    SDL_RenderCopy(r, g_mat[hit].t, NULL, &d);
}

void glook_mats_free(void) {
    for (int i = 0; i < MAT_N; ++i) if (g_mat[i].t) SDL_DestroyTexture(g_mat[i].t);
    memset(g_mat, 0, sizeof(g_mat));
    g_mat_r = NULL;
}

/* ---- covers ---- */

int glook_art(SDL_Renderer *r, int x, int y, int w, int h, const game_rom_t *rom) {
    SDL_Rect src;
    SDL_Texture *t = rom ? games_cover_get_src(r, rom, &src) : NULL;
    if (!t || src.w <= 0 || src.h <= 0 || w <= 0 || h <= 0) return 0;
    float sc = (float)w / src.w;
    if ((float)h / src.h < sc) sc = (float)h / src.h;
    int dw = (int)(src.w * sc + 0.5f), dh = (int)(src.h * sc + 0.5f);
    SDL_Rect d = {x + (w - dw) / 2, y + (h - dh) / 2, dw, dh};
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
#endif
    SDL_RenderCopy(r, t, &src, &d);
    return 1;
}

int glook_art_fill(SDL_Renderer *r, int x, int y, int w, int h, const game_rom_t *rom) {
    SDL_Rect src;
    SDL_Texture *t = rom ? games_cover_get_src(r, rom, &src) : NULL;
    if (!t || src.w <= 0 || src.h <= 0 || w <= 0 || h <= 0) return 0;
    if ((long long)src.w * h > (long long)src.h * w) {   /* art wider than cell: crop sides */
        int cw = (int)((long long)src.h * w / h);
        if (cw < 1) cw = 1;
        if (cw > src.w) cw = src.w;
        src.x += (src.w - cw) / 2;
        src.w = cw;
    } else {                                            /* art taller than cell: crop top/bottom */
        int ch = (int)((long long)src.w * h / w);
        if (ch < 1) ch = 1;
        if (ch > src.h) ch = src.h;
        src.y += (src.h - ch) / 2;
        src.h = ch;
    }
    SDL_Rect d = {x, y, w, h};
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
#endif
    SDL_RenderCopy(r, t, &src, &d);
    return 1;
}
