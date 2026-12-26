/* SPDX-License-Identifier: AGPL-3.0-only */
/* Stickers and tilted pieces of the console games catalog (games_look.h).
 * A rotation is a SDL_RenderCopyEx, several ms on the A133P's software
 * renderer, so every tilted thing is rotated once into its own transparent
 * texture (cached by key) and blitted plainly after that. */
#include "domains/games/games_look.h"
#include "core/draw.h"
#include "core/fun.h"
#include "core/kb.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static Uint32 g_tick;

/* Bounding box of a w x h box rotated by deg. */
static void rot_box(int w, int h, float deg, int *bw, int *bh) {
    float a = fabsf(deg) * 3.14159265f / 180.0f, c = cosf(a), s = sinf(a);
    *bw = (int)(w * c + h * s + 2.5f);
    *bh = (int)(w * s + h * c + 2.5f);
}

/* draw() onto a transparent w x h target, then (deg != 0) rotated into a
 * second one sized to the rotated box. */
static SDL_Texture *bake(SDL_Renderer *r, int w, int h, float deg, SDL_Color edge, glook_draw_fn draw, void *ud,
                         int *bw, int *bh) {
    fun_target_t sv;
    edge.a = 0;   /* transparent, but anti-aliased edges keep the fill colour */
    SDL_Texture *t = fun_target_begin(r, w, h, edge, &sv);
    if (!t) return NULL;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    draw(r, ud);
    fun_target_end(r, &sv);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    *bw = w; *bh = h;
    if (fabsf(deg) < 0.05f) return t;
    int rw, rh;
    rot_box(w, h, deg, &rw, &rh);
    SDL_Texture *rt = fun_target_begin(r, rw, rh, edge, &sv);
    if (!rt) return t;
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
#endif
    SDL_Rect d = {(rw - w) / 2, (rh - h) / 2, w, h};
    SDL_RenderCopyEx(r, t, NULL, &d, (double)deg, NULL, SDL_FLIP_NONE);
    fun_target_end(r, &sv);
    SDL_SetTextureBlendMode(rt, SDL_BLENDMODE_BLEND);
    SDL_DestroyTexture(t);
    *bw = rw; *bh = rh;
    return rt;
}

/* ---- stickers ---- */

#define STK_N 24
typedef struct { char text[40]; int px, d, deg, w, h, bw, bh; SDL_Color bg, fg; SDL_Texture *t; Uint32 used; } stk_t;
static stk_t         g_stk[STK_N];
static SDL_Renderer *g_stk_r;

typedef struct { font_ctx_t *f; const char *text; int px, w, h, d; SDL_Color bg, fg; } stk_job_t;

static void stk_draw(SDL_Renderer *r, void *ud) {
    const stk_job_t *j = ud;
    draw_rrect(r, 0, 0, j->w, j->h, j->d ? j->d / 2 : 10, j->bg);
    font_draw_center(j->f, r, j->text, j->w / 2, kb_ty(j->h / 2, j->px), j->px, FONT_BOLD, j->fg);
}

static int same(SDL_Color a, SDL_Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

int glook_sticker(SDL_Renderer *r, font_ctx_t *f, int rx, int y, const char *text, int px, SDL_Color bg,
                  SDL_Color fg, int d, int deg) {
    if (!text || !text[0]) return 0;
    int w = d ? d : font_measure(f, text, px, FONT_BOLD) + 20, h = d ? d : px + 12;
    if (!r) return w;
    if (g_stk_r != r) { memset(g_stk, 0, sizeof(g_stk)); g_stk_r = r; }
    int hit = -1, old = 0;
    for (int i = 0; i < STK_N; ++i) {
        stk_t *s = &g_stk[i];
        if (s->t && s->px == px && s->d == d && s->deg == deg && same(s->bg, bg) && same(s->fg, fg) &&
            strncmp(s->text, text, sizeof(s->text) - 1) == 0) { hit = i; break; }
        if (s->used < g_stk[old].used) old = i;
    }
    if (hit < 0) {
        stk_job_t j = {f, text, px, w, h, d, bg, fg};
        int bw, bh;
        SDL_Texture *t = bake(r, w, h, (float)deg, bg, stk_draw, &j, &bw, &bh);
        if (!t) {   /* no render targets: untilted, live */
            draw_rrect(r, rx - w, y, w, h, d ? d / 2 : 10, bg);
            font_draw_center(f, r, text, rx - w / 2, kb_ty(y + h / 2, px), px, FONT_BOLD, fg);
            return w;
        }
        stk_t *s = &g_stk[old];
        if (s->t) SDL_DestroyTexture(s->t);
        memset(s, 0, sizeof(*s));
        snprintf(s->text, sizeof(s->text), "%s", text);
        s->px = px; s->d = d; s->deg = deg; s->w = w; s->h = h; s->bw = bw; s->bh = bh;
        s->bg = bg; s->fg = fg; s->t = t;
        hit = old;
    }
    stk_t *s = &g_stk[hit];
    s->used = ++g_tick;
    SDL_Rect dst = {rx - s->w / 2 - s->bw / 2, y + s->h / 2 - s->bh / 2, s->bw, s->bh};
    SDL_RenderCopy(r, s->t, NULL, &dst);
    return w;
}

/* ---- tilted pieces ---- */

#define TLT_N 8
typedef struct { Uint32 id; int w, h, bw, bh; float deg; SDL_Texture *t; Uint32 used; } tlt_t;
static tlt_t         g_tlt[TLT_N];
static SDL_Renderer *g_tlt_r;

void glook_tilted(SDL_Renderer *r, Uint32 id, int w, int h, float deg, int cx, int cy, SDL_Color edge,
                  glook_draw_fn draw, void *ud) {
    if (g_tlt_r != r) { memset(g_tlt, 0, sizeof(g_tlt)); g_tlt_r = r; }
    int hit = -1, old = 0;
    for (int i = 0; i < TLT_N; ++i) {
        tlt_t *s = &g_tlt[i];
        if (s->t && s->id == id && s->w == w && s->h == h && s->deg == deg) { hit = i; break; }
        if (s->used < g_tlt[old].used) old = i;
    }
    if (hit < 0) {
        int bw, bh;
        SDL_Texture *t = bake(r, w, h, deg, edge, draw, ud, &bw, &bh);
        if (!t) {   /* no render targets: untilted, live */
            SDL_Rect vp, keep;
            SDL_RenderGetViewport(r, &keep);
            vp = (SDL_Rect){keep.x + cx - w / 2, keep.y + cy - h / 2, w, h};
            SDL_RenderSetViewport(r, &vp);
            draw(r, ud);
            SDL_RenderSetViewport(r, &keep);
            return;
        }
        tlt_t *s = &g_tlt[old];
        if (s->t) SDL_DestroyTexture(s->t);
        *s = (tlt_t){id, w, h, bw, bh, deg, t, 0};
        hit = old;
    }
    tlt_t *s = &g_tlt[hit];
    s->used = ++g_tick;
    SDL_Rect dst = {cx - s->bw / 2, cy - s->bh / 2, s->bw, s->bh};
    SDL_RenderCopy(r, s->t, NULL, &dst);
}

void glook_shutdown(void) {
    for (int i = 0; i < STK_N; ++i) if (g_stk[i].t) SDL_DestroyTexture(g_stk[i].t);
    memset(g_stk, 0, sizeof(g_stk));
    g_stk_r = NULL;
    for (int i = 0; i < TLT_N; ++i) if (g_tlt[i].t) SDL_DestroyTexture(g_tlt[i].t);
    memset(g_tlt, 0, sizeof(g_tlt));
    g_tlt_r = NULL;
    glook_mats_free();
}
