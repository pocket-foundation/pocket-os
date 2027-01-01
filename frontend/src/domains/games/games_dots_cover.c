/* SPDX-License-Identifier: AGPL-3.0-only */
/* Whole covers for the walls of the new look (games_dots.h): each is scaled, dimmed and its corners cut once per size, on
 * the colour it stands on, so a frame only copies it. They come from the cache of games_cover.h, which reads the card. */
#include "core/draw.h"
#include "core/fun.h"
#include "core/ui.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_cover_job.h"
#include "domains/games/games_dots.h"
#include "domains/games/games_look.h"

#include <string.h>

#define KEEP 44
typedef struct { Uint32 rom, key, used; int w, h; SDL_Texture *t; } card_t;   /* rom: whose, key: also in what box and how */
static card_t        g_c[KEEP];
static SDL_Renderer *g_r;
static Uint32        g_tick;

void gd_covers_free(void) {
    for (int i = 0; i < KEEP; ++i) if (g_c[i].t) SDL_DestroyTexture(g_c[i].t);
    memset(g_c, 0, sizeof(g_c));
}

SDL_Color gd_dim(const theme_t *th) { SDL_Color c = th->bg; c.a = ui_light() ? 51 : 97; return c; }

static Uint32 rom_key(const game_rom_t *rom) { return glook_hash(rom->path, games_cover_gen() * 7u + 3u) | 1u; }

/* What the cache says; its size is known as soon as any size of it was made. */
static gd_state_t look(SDL_Renderer *r, const game_rom_t *rom, int ask, cover_look_t *c) {
    cover_state_t st = games_cover_look(r, rom, ask, c);
    if (st == COVER_READY && c->iw <= 0) { c->iw = c->src.w; c->ih = c->src.h; }
    return st == COVER_READY ? GD_COVER : st == COVER_NONE ? GD_NONE : GD_WAIT;
}

gd_state_t gd_size(SDL_Renderer *r, const game_rom_t *rom, int bw, int bh, int ask, int *w, int *h) {
    cover_look_t c;
    Uint32 k = rom_key(rom);
    for (int i = 0; g_r == r && i < KEEP; ++i)
        if (g_c[i].t && g_c[i].rom == k) { cover_job_fit(g_c[i].w, g_c[i].h, bw, bh, w, h); return GD_COVER; }
    gd_state_t st = look(r, rom, ask, &c);
    if (st == GD_COVER) cover_job_fit(c.iw, c.ih, bw, bh, w, h);
    else cover_job_fit(glook_ratio(rom->con), 100, bw, bh, w, h);
    return st;
}

static SDL_Texture *bake(const dk_t *k, const cover_look_t *c, int w, int h, int rad, int dim, SDL_Color ground) {
    fun_target_t sv;
    SDL_Texture *t = fun_target_begin(k->r, w, h, ground, &sv);
    if (!t) return NULL;
    SDL_SetRenderDrawBlendMode(k->r, SDL_BLENDMODE_BLEND);
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(c->tex, SDL_ScaleModeLinear);
#endif
    SDL_RenderCopy(k->r, c->tex, &c->src, NULL);
    if (dim) draw_rect(k->r, 0, 0, w, h, gd_dim(k->th));
    dots_round(k->r, (SDL_Rect){0, 0, w, h}, rad, ground);
    fun_target_end(k->r, &sv);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    return t;
}

/* It is there in that size now, or why not. */
static gd_state_t card(const dk_t *k, const game_rom_t *rom, SDL_Rect q, int rad, int dim, SDL_Color ground, card_t **out) {
    if (g_r != k->r) { memset(g_c, 0, sizeof(g_c)); g_r = k->r; }
    Uint32 who = rom_key(rom), key = who;
    const Uint32 v[] = {(Uint32)q.w, (Uint32)q.h, (Uint32)rad, (Uint32)dim, (Uint32)ground.r << 16 | ground.g << 8 | ground.b};
    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) { key = (key ^ v[i]) * 16777619u; key ^= key >> 15; }
    card_t *old = &g_c[0], *hit = NULL;
    for (int i = 0; i < KEEP && !hit; ++i) {
        if (g_c[i].t && g_c[i].key == key && g_c[i].rom == who) hit = &g_c[i];
        else if (g_c[i].used < old->used) old = &g_c[i];
    }
    if (!hit) {
        cover_look_t c;
        gd_state_t st = look(k->r, rom, 1, &c);
        if (st != GD_COVER) return st;
        int w, h;
        cover_job_fit(c.iw, c.ih, q.w, q.h, &w, &h);
        SDL_Texture *t = bake(k, &c, w, h, rad, dim, ground);
        if (!t) return GD_WAIT;
        if (old->t) SDL_DestroyTexture(old->t);
        *old = (card_t){who, key, 0, w, h, t};
        hit = old;
    }
    hit->used = ++g_tick;
    *out = hit;
    return GD_COVER;
}

static SDL_Rect middle(SDL_Rect q, int w, int h) { return (SDL_Rect){q.x + (q.w - w) / 2, q.y + (q.h - h) / 2, w, h}; }

gd_state_t gd_cover(const dk_t *k, const game_rom_t *rom, SDL_Rect q, int rad, int dim, SDL_Color ground, SDL_Rect *at) {
    card_t *c;
    gd_state_t st = card(k, rom, q, rad, dim, ground, &c);
    if (st != GD_COVER) return st;
    SDL_Rect d = middle(q, c->w, c->h);
    SDL_RenderCopy(k->r, c->t, NULL, &d);
    if (at) *at = d;
    return GD_COVER;
}

static int mix(int a, int b, float f) { return (int)((float)a + (float)(b - a) * f + 0.5f); }

gd_state_t gd_cover_grow(const dk_t *k, const game_rom_t *rom, SDL_Rect small, SDL_Rect big, int rad, SDL_Color ground, float f, SDL_Rect *at) {
    card_t *c;
    gd_state_t st = card(k, rom, big, rad, 0, ground, &c);   /* the large one, scaled: no size between is ever made */
    if (st != GD_COVER) return st;
    int w, h;
    cover_job_fit(c->w, c->h, small.w, small.h, &w, &h);
    SDL_Rect a = middle(small, w, h), b = middle(big, c->w, c->h), d = {mix(a.x, b.x, f), mix(a.y, b.y, f), mix(a.w, b.w, f), mix(a.h, b.h, f)};
    SDL_Color v = gd_dim(k->th);
    v.a = (Uint8)((float)v.a * (1 - f));
    SDL_RenderCopy(k->r, c->t, NULL, &d);
    SDL_SetRenderDrawBlendMode(k->r, SDL_BLENDMODE_BLEND);
    draw_rect(k->r, d.x, d.y, d.w, d.h, v);
    dots_round(k->r, d, rad, ground);
    *at = d;
    return GD_COVER;
}
