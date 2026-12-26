/* SPDX-License-Identifier: AGPL-3.0-only */
/* Colour families and flat patterns (core/fun.h). Same rules as resolve() in
 * docs/pocketos-v5-fun-mock.html: tint = surface mixed 20 % towards the
 * accent, deep = 40 % (42 % on a dark base), pat = tint mixed 20 % (16 %)
 * further; tint and deep are pushed towards white (light base) or the case
 * colour (dark base) until the text pairs reach 4.5:1. */
#include "core/fun.h"
#include "core/draw.h"

#include <math.h>
#include <string.h>

static SDL_Color mix(SDL_Color a, SDL_Color b, float t) {
    SDL_Color c = {(Uint8)(a.r + (b.r - a.r) * t + 0.5f), (Uint8)(a.g + (b.g - a.g) * t + 0.5f),
                   (Uint8)(a.b + (b.b - a.b) * t + 0.5f), 255};
    return c;
}

static float chan(Uint8 v) {
    float x = v / 255.0f;
    return x <= 0.03928f ? x / 12.92f : powf((x + 0.055f) / 1.055f, 2.4f);
}

static float lum(SDL_Color c) { return 0.2126f * chan(c.r) + 0.7152f * chan(c.g) + 0.0722f * chan(c.b); }

float fun_contrast(SDL_Color a, SDL_Color b) {
    float x = lum(a), y = lum(b);
    return x > y ? (x + 0.05f) / (y + 0.05f) : (y + 0.05f) / (x + 0.05f);
}

static struct { SDL_Color key[4]; fun_fam_t fam[FAM_COUNT]; int ok; } g_cache;

static SDL_Color fit(const theme_t *th, SDL_Color c, int dark, int with_muted) {
    SDL_Color white = {255, 255, 255, 255}, end = dark ? th->bg : white;
    for (int n = 0; n < 14; ++n) {
        float cr = fun_contrast(th->text, c);
        if (with_muted) { float m = fun_contrast(th->muted, c); if (m < cr) cr = m; }
        if (cr >= 4.5f) break;
        c = mix(c, end, 0.18f);
    }
    return c;
}

const fun_fam_t *fun_fam(const theme_t *th, int fam) {
    if (fam < 0 || fam >= FAM_COUNT) fam = FAM_GREY;
    SDL_Color key[4] = {th->bg, th->surface, th->text, th->accent};
    if (!g_cache.ok || memcmp(key, g_cache.key, sizeof(key)) != 0) {
        memcpy(g_cache.key, key, sizeof(key));
        int dark = lum(th->bg) < 0.2f;
        SDL_Color blue = th->fam_blue.a ? th->fam_blue : th->accent;   /* console: accent is coral */
        const SDL_Color acc[4] = {blue, th->play, th->esc, th->danger};
        for (int i = 0; i < 4; ++i) {
            fun_fam_t *f = &g_cache.fam[i];
            f->tint = fit(th, mix(th->surface, acc[i], 0.2f), dark, 1);
            f->deep = fit(th, mix(th->surface, acc[i], dark ? 0.42f : 0.4f), dark, 0);
            f->pat = mix(f->tint, acc[i], dark ? 0.11f : 0.13f);   /* mock: .16 / .2, toned down on the panel */
        }
        g_cache.fam[FAM_GREY].tint = th->surface;
        g_cache.fam[FAM_GREY].deep = th->surface_2;
        g_cache.fam[FAM_GREY].pat = mix(th->surface, th->surface_2, 0.45f);   /* mock .7: too loud on the panel */
        g_cache.ok = 1;
    }
    return &g_cache.fam[fam];
}

/* ---- patterns: a 32 px period, baked once into a 128 x 128 white alpha tile ---- */

#define PT 32
#define PB 128
static SDL_Texture  *g_pat[PAT_COUNT];
static SDL_Renderer *g_pat_r;

static Uint8 pat_alpha(int pat, int x, int y) {
    float fx = x % PT + 0.5f, fy = y % PT + 0.5f, d;
    switch (pat) {
    case PAT_GRID:    return (x % PT < 2 || y % PT < 2) ? 255 : 0;
    case PAT_DOTS:    d = hypotf(fx - 16, fy - 16) - 3.5f; break;           /* r 3.5 dot per cell */
    case PAT_STRIPES: { int k = (x + y) % 22; return k < 6 ? 255 : 0; }      /* 45 deg, 6 on / 16 off */
    case PAT_RINGS:   d = fabsf(hypotf(fx - 16, fy - 16) - 10.0f) - 2.0f; break;   /* one 4 px ring per cell */
    default:          return 0;
    }
    return d <= -0.5f ? 255 : d >= 0.5f ? 0 : (Uint8)(255 * (0.5f - d));
}

static SDL_Texture *pat_tex(SDL_Renderer *r, int pat) {
    if (g_pat_r != r) { memset(g_pat, 0, sizeof(g_pat)); g_pat_r = r; }
    if (g_pat[pat]) return g_pat[pat];
    /* stripes repeat every 22 px on the diagonal: bake 132 px (6 periods) */
    int n = pat == PAT_STRIPES ? 132 : PB;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, n, n, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return NULL;
    Uint32 *px = (Uint32 *)s->pixels;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) px[y * (s->pitch / 4) + x] = ((Uint32)pat_alpha(pat, x, y) << 24) | 0xFFFFFF;
    g_pat[pat] = SDL_CreateTextureFromSurface(r, s);
    SDL_FreeSurface(s);
    if (g_pat[pat]) SDL_SetTextureBlendMode(g_pat[pat], SDL_BLENDMODE_BLEND);
    return g_pat[pat];
}

static int isect(SDL_Rect *a, const SDL_Rect *b) {
    SDL_Rect o;
    if (!SDL_IntersectRect(a, b, &o)) return 0;
    *a = o;
    return 1;
}

void fun_pattern(SDL_Renderer *r, int pat, SDL_Color c, int x, int y, int w, int h, int rad, SDL_Color outside) {
    if (pat <= PAT_NONE || pat >= PAT_COUNT || w <= 2 * rad || h <= 2 * rad) return;
    SDL_Texture *t = pat_tex(r, pat);
    if (!t) return;
    int tw = 0;
    SDL_QueryTexture(t, NULL, NULL, &tw, NULL);
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    SDL_Rect keep, q = {x, y, w, h};
    int had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &keep);
    if (had && !isect(&q, &keep)) return;
    SDL_RenderSetClipRect(r, &q);
    for (int ty = y; ty < y + h; ty += tw)   /* anchored at the card, so it never swims */
        for (int tx = x; tx < x + w; tx += tw) {
            SDL_Rect d = {tx, ty, tw, tw};
            if (d.x + d.w <= q.x || d.x >= q.x + q.w || d.y + d.h <= q.y || d.y >= q.y + q.h) continue;
            SDL_RenderCopy(r, t, NULL, &d);
        }
    /* round the corners back: a ring outside the card's own shape, clipped to its box */
    draw_ring(r, x - rad, y - rad, w + 2 * rad, h + 2 * rad, 2 * rad, rad, outside);
    SDL_RenderSetClipRect(r, had ? &keep : NULL);
}

/* ---- render-to-texture helpers (shared with fun_sticker.c) ---- */

SDL_Texture *fun_target_begin(SDL_Renderer *r, int w, int h, SDL_Color clear, fun_target_t *sv) {
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (!t) return NULL;
    sv->prev = SDL_GetRenderTarget(r);
    SDL_RenderGetViewport(r, &sv->vp);
    sv->had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &sv->clip);
    if (SDL_SetRenderTarget(r, t) != 0) { SDL_DestroyTexture(t); return NULL; }
    SDL_RenderSetViewport(r, NULL);
    SDL_RenderSetClipRect(r, NULL);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, clear.r, clear.g, clear.b, clear.a);
    SDL_RenderClear(r);
    return t;
}

void fun_target_end(SDL_Renderer *r, const fun_target_t *sv) {
    SDL_SetRenderTarget(r, sv->prev);
    SDL_RenderSetViewport(r, &sv->vp);
    SDL_RenderSetClipRect(r, sv->had ? &sv->clip : NULL);
}

/* ---- family cards: baked once per size / family / pattern / theme into an
 * opaque texture (corners already in the case colour), then one plain copy
 * per frame: patterns are many blended blits, far too slow per frame on the
 * A133P's software renderer. ---- */

#define CARD_N 14
static struct { int w, h, rad, fam, pat; SDL_Color bg, tint; SDL_Texture *t; Uint32 used; } g_card[CARD_N];
static SDL_Renderer *g_card_r;

static int same_c(SDL_Color a, SDL_Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

void fun_card(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int rad, int fam, int pat) {
    const fun_fam_t *f = fun_fam(th, fam);
    if (pat == PAT_NONE || w <= 0 || h <= 0) { draw_rrect(r, x, y, w, h, rad, f->tint); return; }
    if (g_card_r != r) { memset(g_card, 0, sizeof(g_card)); g_card_r = r; }
    int hit = -1, old = 0;
    for (int i = 0; i < CARD_N; ++i) {
        if (g_card[i].t && g_card[i].w == w && g_card[i].h == h && g_card[i].rad == rad && g_card[i].fam == fam &&
            g_card[i].pat == pat && same_c(g_card[i].bg, th->bg) && same_c(g_card[i].tint, f->tint)) { hit = i; break; }
        if (g_card[i].used < g_card[old].used) old = i;
    }
    if (hit < 0) {
        if (g_card[old].t) SDL_DestroyTexture(g_card[old].t);
        memset(&g_card[old], 0, sizeof(g_card[old]));
        fun_target_t sv;
        SDL_Color bg = th->bg;
        bg.a = 255;
        SDL_Texture *t = fun_target_begin(r, w, h, bg, &sv);
        if (!t) {   /* no render targets: draw it every frame */
            draw_rrect(r, x, y, w, h, rad, f->tint);
            fun_pattern(r, pat, f->pat, x, y, w, h, rad, th->bg);
            return;
        }
        draw_rrect(r, 0, 0, w, h, rad, f->tint);
        fun_pattern(r, pat, f->pat, 0, 0, w, h, rad, th->bg);
        fun_target_end(r, &sv);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
        g_card[old].t = t; g_card[old].w = w; g_card[old].h = h; g_card[old].rad = rad;
        g_card[old].fam = fam; g_card[old].pat = pat; g_card[old].bg = th->bg; g_card[old].tint = f->tint;
        hit = old;
    }
    g_card[hit].used = SDL_GetTicks() | 1;
    SDL_Rect d = {x, y, w, h};
    SDL_RenderCopy(r, g_card[hit].t, NULL, &d);
}

/* ---- baked layers: one opaque texture per (id, size, theme), LRU ---- */

#define BAKE_N 12
static struct { Uint32 id, th; int w, h; SDL_Texture *t; Uint32 used; } g_bake[BAKE_N];

static Uint32 theme_hash(const theme_t *th) {   /* FNV-1a over every token */
    const unsigned char *b = (const unsigned char *)th;
    Uint32 hsh = 2166136261u;
    for (size_t i = 0; i < sizeof(*th); ++i) hsh = (hsh ^ b[i]) * 16777619u;
    return hsh;
}
static SDL_Renderer *g_bake_r;

SDL_Texture *fun_baked(SDL_Renderer *r, const theme_t *th, Uint32 id, int w, int h,
                       void (*draw)(SDL_Renderer *r, void *ud), void *ud) {
    if (g_bake_r != r) { memset(g_bake, 0, sizeof(g_bake)); g_bake_r = r; }
    int hit = -1, old = 0;
    Uint32 tk = theme_hash(th);
    for (int i = 0; i < BAKE_N; ++i) {
        if (g_bake[i].t && g_bake[i].id == id && g_bake[i].w == w && g_bake[i].h == h && g_bake[i].th == tk) {
            hit = i; break;
        }
        if (g_bake[i].used < g_bake[old].used) old = i;
    }
    if (hit < 0) {
        if (g_bake[old].t) SDL_DestroyTexture(g_bake[old].t);
        memset(&g_bake[old], 0, sizeof(g_bake[old]));
        fun_target_t sv;
        SDL_Color bg = th->bg;
        bg.a = 255;
        SDL_Texture *t = fun_target_begin(r, w, h, bg, &sv);
        if (!t) return NULL;
        draw(r, ud);
        fun_target_end(r, &sv);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
        g_bake[old].t = t; g_bake[old].id = id; g_bake[old].w = w; g_bake[old].h = h;
        g_bake[old].th = tk;
        hit = old;
    }
    g_bake[hit].used = SDL_GetTicks() | 1;
    return g_bake[hit].t;
}

void fun_color_shutdown(void) {
    for (int i = 0; i < BAKE_N; ++i) if (g_bake[i].t) SDL_DestroyTexture(g_bake[i].t);
    memset(g_bake, 0, sizeof(g_bake));
    g_bake_r = NULL;
    for (int i = 0; i < CARD_N; ++i) if (g_card[i].t) SDL_DestroyTexture(g_card[i].t);
    memset(g_card, 0, sizeof(g_card));
    g_card_r = NULL;
    for (int i = 0; i < PAT_COUNT; ++i) if (g_pat[i]) SDL_DestroyTexture(g_pat[i]);
    memset(g_pat, 0, sizeof(g_pat));
    g_pat_r = NULL;
}
