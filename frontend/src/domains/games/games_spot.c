/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pictures of where the player stopped (games_spot.h). */
#include "domains/games/games_spot.h"
#include "core/dev_mode.h"
#include "core/dots.h"
#include "core/motion.h"
#include "domains/games/games_look.h"
#include "domains/games/games_saves.h"
#include "domains/games/games_state.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TW GST_THUMB_W
#define TH GST_THUMB_H
#define SMALL_N 12

enum { SZ_SMALL = 0, SZ_STRIP };
typedef struct { Uint32 key; int used, w, h; SDL_Texture *t; Uint32 stamp; } spot_t;   /* used with t NULL: no picture */
static spot_t        g_small[SMALL_N], g_strip;
static SDL_Renderer *g_r;
static Uint32        g_tick;
static int           g_reads;

void games_corner_copy(SDL_Renderer *r, SDL_Texture *t, int x, int y, int w, int h, int rad, int flat_bottom) {
    int mid = h - rad - (flat_bottom ? 0 : rad);
    SDL_Rect top = {0, 0, w, rad}, body = {0, rad, w, mid}, bot = {0, h - rad, w, rad};
    SDL_Rect dt = {x, y, w, rad}, dm = {x, y + rad, w, mid}, db = {x, y + h - rad, w, rad};
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_RenderCopy(r, t, &top, &dt);
    if (!flat_bottom) SDL_RenderCopy(r, t, &bot, &db);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    SDL_RenderCopy(r, t, &body, &dm);
}

static int read_thumb(const game_rom_t *rom, uint16_t *px) {
    char p[800];
    uint8_t h[16];
    games_saves_thumb_path(rom, p, sizeof(p));
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    int ok = fread(h, 1, sizeof(h), f) == sizeof(h) && !memcmp(h, "PSTH", 4) && (h[4] | h[5] << 8) == TW &&
             (h[6] | h[7] << 8) == TH && fread(px, 2, TW * TH, f) == TW * TH;
    fclose(f);
    return ok;
}

static uint32_t rgb(uint16_t c) {
    uint32_t r = c >> 11, g = c >> 5 & 63, b = c & 31;
    return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}

/* Mean of a 2 x 2 block, per channel. */
static uint32_t mean4(const uint16_t *s) {
    uint32_t a = rgb(s[0]), b = rgb(s[1]), c = rgb(s[TW]), d = rgb(s[TW + 1]), o = 0;
    for (int sh = 0; sh < 24; sh += 8) o |= (((a >> sh & 255) + (b >> sh & 255) + (c >> sh & 255) + (d >> sh & 255) + 2) / 4) << sh;
    return o;
}

static SDL_Texture *bake(SDL_Renderer *r, const game_rom_t *rom, int size, int *w, int *h) {
    *w = size == SZ_STRIP ? TW : SPOT_W;
    *h = size == SZ_STRIP ? TH : SPOT_H;
    uint16_t *src = malloc(TW * TH * 2);
    uint32_t *px = malloc((size_t)*w * (size_t)*h * 4);
    SDL_Texture *t = NULL;
    if (src && px && read_thumb(rom, src)) {
        for (int y = 0; y < *h; ++y)
            for (int x = 0; x < *w; ++x) {
                uint32_t c = size == SZ_STRIP ? rgb(src[y * TW + x]) : mean4(&src[y * 2 * TW + x * 2]);
                float cv = glook_cov(x, y, *w, *h, 10);
                px[y * *w + x] = (uint32_t)(cv * 255.0f + 0.5f) << 24 | c;
            }
        t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, *w, *h);
        if (t) SDL_UpdateTexture(t, NULL, px, *w * 4);
    }
    free(src);
    free(px);
    return t;
}

void games_spot_flush(void) {
    for (int i = 0; i < SMALL_N; ++i) if (g_small[i].t) SDL_DestroyTexture(g_small[i].t);
    if (g_strip.t) SDL_DestroyTexture(g_strip.t);
    memset(g_small, 0, sizeof(g_small));
    memset(&g_strip, 0, sizeof(g_strip));
}

void games_spot_begin_frame(void) { g_reads = 0; }

static Uint32 key_of(const game_rom_t *rom, int size) {
    return glook_hash(rom->path, (Uint32)games_saved_at(rom) * 31u + (Uint32)size);
}

/* Its picture comes after its state: not read before, or it would count as "no picture". */
static int not_yet(const game_rom_t *rom) {
    char p[800];
    if (!games_state_busy()) return 0;
    games_saves_thumb_path(rom, p, sizeof(p));
    if (!games_state_writes(p)) return 0;
    motion_poke();
    return 1;
}

static void check_renderer(SDL_Renderer *r) { if (g_r != r) { games_spot_flush(); g_r = r; } }

/* The picture as saved, read at rest. */
static SDL_Texture *strip(SDL_Renderer *r, const game_rom_t *rom, int rest) {
    check_renderer(r);
    Uint32 k = key_of(rom, SZ_STRIP);
    if (!g_strip.used || g_strip.key != k) {
        if (!rest || not_yet(rom)) return NULL;
        if (g_strip.t) SDL_DestroyTexture(g_strip.t);
        g_strip = (spot_t){k, 1, 0, 0, NULL, 0};
        g_strip.t = bake(r, rom, SZ_STRIP, &g_strip.w, &g_strip.h);
    }
    return g_strip.t;
}

int games_spot_strip(SDL_Renderer *r, const game_rom_t *rom, int x, int y, int rest) {
    SDL_Texture *t = strip(r, rom, rest);
    if (t) games_corner_copy(r, t, x, y, g_strip.w, g_strip.h, 10, 0);
    return t != NULL;
}

int games_spot_fill(SDL_Renderer *r, const game_rom_t *rom, SDL_Rect q, int rad, SDL_Color ground, int rest) {
    SDL_Texture *t = strip(r, rom, rest);
    if (!t || q.w < 1 || q.h < 1) return 0;
    SDL_Rect s = {0, 0, TW, TH};
    if (q.w * TH > q.h * TW) { s.h = TW * q.h / q.w; s.y = (TH - s.h) / 2; }
    else { s.w = TH * q.w / q.h; s.x = (TW - s.w) / 2; }
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
#endif
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_RenderCopy(r, t, &s, &q);
    dots_round(r, q, rad, ground);
    return 1;
}

int games_spot_small(SDL_Renderer *r, const game_rom_t *rom, int x, int y) {
    check_renderer(r);
    Uint32 k = key_of(rom, SZ_SMALL);
    int hit = -1, old = 0;
    for (int i = 0; i < SMALL_N; ++i) {
        if (g_small[i].used && g_small[i].key == k) { hit = i; break; }
        if (g_small[i].stamp < g_small[old].stamp) old = i;
    }
    if (hit < 0) {
        if (not_yet(rom)) return -1;
        if (g_reads++ && !dev_snapshot_active()) { motion_poke(); return -1; }
        spot_t *s = &g_small[hit = old];
        if (s->t) SDL_DestroyTexture(s->t);
        *s = (spot_t){k, 1, 0, 0, NULL, 0};
        s->t = bake(r, rom, SZ_SMALL, &s->w, &s->h);
    }
    spot_t *s = &g_small[hit];
    s->stamp = ++g_tick;
    if (!s->t) return 0;
    games_corner_copy(r, s->t, x, y, s->w, s->h, 10, 0);
    return 1;
}
