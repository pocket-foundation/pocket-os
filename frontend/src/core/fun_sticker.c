/* SPDX-License-Identifier: AGPL-3.0-only */
/* Stickers, the chunky battery pill, the leaning cover and the greeting
 * (core/fun.h). A sticker is rendered once into a small texture and only
 * blitted (rotated) after that; the cache is keyed by text, family, tilt
 * and the two colours, so a theme change simply misses and refills it. */
#include "core/fun.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/sprite.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define STK_N   16
#define STK_PX  20
#define STK_PAD 13
#define STK_R   12

typedef struct {
    char          text[48];
    int           fam, tilt, w, bw, bh;   /* bw x bh: the baked (rotated) texture */
    SDL_Color     bg, fg;
    SDL_Texture  *t;
    Uint32        used;
} stk_t;

static stk_t         g_stk[STK_N];
/* Two baked poses of the one cover on screen (resting / focused). */
static struct { SDL_Texture *art, *t; int sz, bw, bh; float deg, scale; } g_cov[2];

static SDL_Renderer *g_stk_r;

void fun_shutdown(void) {
    for (int i = 0; i < STK_N; ++i) if (g_stk[i].t) SDL_DestroyTexture(g_stk[i].t);
    memset(g_stk, 0, sizeof(g_stk));
    g_stk_r = NULL;
    for (int i = 0; i < 2; ++i) if (g_cov[i].t) SDL_DestroyTexture(g_cov[i].t);
    memset(g_cov, 0, sizeof(g_cov));
    fun_color_shutdown();
    fun_enter_free();
}

static int same(SDL_Color a, SDL_Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

/* Bounding box of a w x h box rotated by deg. */
static void rot_box(int w, int h, float deg, int *bw, int *bh) {
    float a = fabsf(deg) * 3.14159265f / 180.0f, c = cosf(a), sn = sinf(a);
    *bw = (int)(w * c + h * sn + 2.5f);
    *bh = (int)(w * sn + h * c + 2.5f);
}

/* Copy `src` rotated by deg into a new transparent texture of its rotated
 * bounding box, once; afterwards it is a plain blit (rotating per frame cost
 * several ms per sticker on the A133P software renderer). */
static SDL_Texture *bake_rotated(SDL_Renderer *r, SDL_Texture *src, int w, int h, float deg, SDL_Color edge,
                                 int *bw, int *bh) {
    rot_box(w, h, deg, bw, bh);
    fun_target_t sv;
    edge.a = 0;
    SDL_Texture *t = fun_target_begin(r, *bw, *bh, edge, &sv);
    if (!t) return NULL;
    SDL_SetTextureBlendMode(src, SDL_BLENDMODE_BLEND);
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(src, SDL_ScaleModeLinear);
#endif
    SDL_Rect d = {(*bw - w) / 2, (*bh - h) / 2, w, h};
    SDL_RenderCopyEx(r, src, NULL, &d, (double)deg, NULL, SDL_FLIP_NONE);
    fun_target_end(r, &sv);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}

/* The sticker, flat then (when tilted) rotated, into its own texture. */
static SDL_Texture *bake(SDL_Renderer *r, font_ctx_t *f, const char *text, int w, int tilt, SDL_Color bg,
                         SDL_Color fg, int *bw, int *bh) {
    fun_target_t sv;
    SDL_Color clear = bg;
    clear.a = 0;   /* transparent, but the AA edge keeps the fill colour */
    SDL_Texture *t = fun_target_begin(r, w, FUN_STICKER_H, clear, &sv);
    if (!t) return NULL;
    draw_rrect(r, 0, 0, w, FUN_STICKER_H, STK_R, bg);
    font_draw(f, r, text, STK_PAD, kb_ty(FUN_STICKER_H / 2, STK_PX), STK_PX, font_disp(f, FD_STICKER, FONT_BOLD), fg);
    fun_target_end(r, &sv);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    *bw = w; *bh = FUN_STICKER_H;
    if (!tilt) return t;
    SDL_Texture *rt = bake_rotated(r, t, w, FUN_STICKER_H, (float)tilt, bg, bw, bh);
    if (!rt) return t;
    SDL_DestroyTexture(t);
    return rt;
}

int fun_sticker(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const char *text,
                int fam, int tilt) {
    if (!text || !text[0]) return 0;
    if (fam == FAM_BLUE) fam = FAM_GREY;   /* blue is for confirm and focus-like things */
    int w = font_measure(f, text, STK_PX, font_disp(f, FD_STICKER, FONT_BOLD)) + 2 * STK_PAD;
    if (!r) return w;
    SDL_Color bg = fun_fam(th, fam)->deep, fg = th->text;
    if (g_stk_r != r) { memset(g_stk, 0, sizeof(g_stk)); g_stk_r = r; }
    int hit = -1, old = 0;
    for (int i = 0; i < STK_N; ++i) {
        stk_t *s = &g_stk[i];
        if (s->t && s->fam == fam && s->tilt == tilt && same(s->bg, bg) && same(s->fg, fg) &&
            strncmp(s->text, text, sizeof(s->text) - 1) == 0) { hit = i; break; }
        if (g_stk[i].used < g_stk[old].used) old = i;
    }
    if (hit < 0) {
        stk_t *s = &g_stk[old];
        if (s->t) SDL_DestroyTexture(s->t);
        memset(s, 0, sizeof(*s));
        s->t = bake(r, f, text, w, tilt, bg, fg, &s->bw, &s->bh);
        if (!s->t) {   /* no render targets: a flat, untilted sticker */
            draw_rrect(r, x, y, w, FUN_STICKER_H, STK_R, bg);
            font_draw(f, r, text, x + STK_PAD, kb_ty(y + FUN_STICKER_H / 2, STK_PX), STK_PX, font_disp(f, FD_STICKER, FONT_BOLD), fg);
            return w;
        }
        snprintf(s->text, sizeof(s->text), "%s", text);
        s->fam = fam; s->tilt = tilt; s->bg = bg; s->fg = fg; s->w = w;
        hit = old;
    }
    g_stk[hit].used = SDL_GetTicks() | 1;
    const stk_t *k = &g_stk[hit];
    SDL_Rect d = {x + (w - k->bw) / 2, y + (FUN_STICKER_H - k->bh) / 2, k->bw, k->bh};
    SDL_RenderCopy(r, k->t, NULL, &d);
    return w;
}

int fun_battery(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int rx, int cy, int pct, int charging) {
    const int w = 76, h = 38, rad = 13, nub = 5;
    int x = rx - nub - 3 - w, y = cy - h / 2;
    draw_rrect(r, rx - nub, cy - 7, nub, 14, 3, th->surface_2);
    draw_rrect(r, x, y, w, h, rad, th->surface_2);
    if (pct > 0) {
        int fw = pct >= 100 ? w : w * pct / 100;
        SDL_Rect keep, q = {x, y, fw, h};
        int had = SDL_RenderIsClipEnabled(r);
        SDL_RenderGetClipRect(r, &keep);
        if (!had || SDL_IntersectRect(&q, &keep, &q)) {
            SDL_RenderSetClipRect(r, &q);
            draw_rrect(r, x, y, w, h, rad, fun_fam(th, pct < 20 && !charging ? FAM_RED : FAM_GREEN)->deep);
        }
        SDL_RenderSetClipRect(r, had ? &keep : NULL);
    }
    char b[8];
    snprintf(b, sizeof(b), "%d%%", pct < 0 ? 0 : pct);
    int px = 20, bs = font_disp(f, FD_BATTERY, FONT_BOLD), tw = font_measure_tnum(f, b, px, bs), bw = charging ? 16 : 0;
    int tx = x + (w - tw - bw) / 2;
    if (charging) { sprite_status(r, STATUS_BOLT, 14, tx - 2, cy - 10, th->text); tx += bw; }
    font_draw_tnum(f, r, b, tx, kb_ty(cy, px), px, bs, th->text);
    return w + 3 + nub;
}

/* Slot of the baked pose (art, sz, deg, scale); -1 when it cannot be baked. */
static int cover_pose(SDL_Renderer *r, SDL_Texture *art, int sz, float deg, float scale, int sw, int sh) {
    int i = scale > 1.0f;
    if (g_cov[i].art != art || g_cov[i].sz != sz || g_cov[i].deg != deg || g_cov[i].scale != scale || !g_cov[i].t) {
        if (g_cov[i].t) SDL_DestroyTexture(g_cov[i].t);
        memset(&g_cov[i], 0, sizeof(g_cov[i]));
        SDL_Color edge = {0, 0, 0, 0};
        g_cov[i].t = bake_rotated(r, art, sw, sh, deg, edge, &g_cov[i].bw, &g_cov[i].bh);
        if (!g_cov[i].t) return -1;
        g_cov[i].art = art; g_cov[i].sz = sz; g_cov[i].deg = deg; g_cov[i].scale = scale;
    }
    return i;
}

static void cover_fit(SDL_Texture *art, int sz, float scale, int *w, int *h, int *sw, int *sh) {
    int tw = 1, th = 1;
    SDL_QueryTexture(art, NULL, NULL, &tw, &th);
    *w = sz; *h = sz * th / tw;
    if (*h > sz) { *h = sz; *w = sz * tw / th; }
    *sw = (int)(*w * scale + 0.5f); *sh = (int)(*h * scale + 0.5f);
}

void fun_cover(SDL_Renderer *r, SDL_Texture *art, int x, int y, int sz, float deg, float scale) {
    int w, h, sw, sh;
    cover_fit(art, sz, scale, &w, &h, &sw, &sh);
    SDL_Rect d = {x + (sz - sw) / 2, y + (sz - sh) / 2, sw, sh};
    if (deg > -0.05f && deg < 0.05f) { SDL_RenderCopy(r, art, NULL, &d); return; }
    int i = cover_pose(r, art, sz, deg, scale, sw, sh);
    if (i < 0) { SDL_RenderCopyEx(r, art, NULL, &d, (double)deg, NULL, SDL_FLIP_NONE); return; }
    SDL_Rect q = {d.x + (sw - g_cov[i].bw) / 2, d.y + (sh - g_cov[i].bh) / 2, g_cov[i].bw, g_cov[i].bh};
    SDL_RenderCopy(r, g_cov[i].t, NULL, &q);
}

void fun_cover_warm(SDL_Renderer *r, SDL_Texture *art, int sz, float deg, float scale) {
    if (!art || (deg > -0.05f && deg < 0.05f)) return;
    int w, h, sw, sh;
    cover_fit(art, sz, scale, &w, &h, &sw, &sh);
    cover_pose(r, art, sz, deg, scale, sw, sh);
}

const char *fun_greeting(int hour, int *night) {
    int n = hour < 5 || hour >= 18;
    if (night) *night = n;
    return hour < 5 ? "Good night" : hour < 12 ? "Good morning" : hour < 18 ? "Good afternoon"
         : hour < 22 ? "Good evening" : "Good night";
}
