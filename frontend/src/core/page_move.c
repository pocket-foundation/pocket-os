/* SPDX-License-Identifier: AGPL-3.0-only */
/* The window between two pages (page_move.h). */
#include "core/page_move.h"
#include "core/dots.h"
#include "core/draw.h"
#include "core/motion.h"
#include "core/moves.h"
#include "core/still.h"
#include "core/types.h"

#define GAP 6   /* air around the window, as between tiles */

static mv_t         g_m;
static SDL_Texture *g_now;    /* the page after it; the one before is still.h's */
static SDL_Rect     g_tile, g_last;
static int          g_close, g_asked, g_bot, g_owns;

void page_move_stop(void) {
    if (g_now) SDL_DestroyTexture(g_now);
    if (g_owns) still_free();   /* an effect of a game may have asked for its own since */
    g_now = NULL;
    g_m.dur = 0;
    g_asked = g_owns = 0;
}

void page_move(SDL_Rect tile, int close) {
    if (mv_level() > 1 || tile.w < 1) return;
    page_move_stop();
    g_tile = tile;
    g_close = close;
    g_asked = g_owns = 1;
    still_want();
}

int page_move_asked(void) { return g_asked; }
int page_move_on(void)    { return g_now != NULL && mv_on(&g_m); }

void page_move_begin(SDL_Renderer *r, int bot) {
    g_asked = 0;
    if (!still_tex(r) || !(g_now = still_take(r, (SDL_Rect){0, 0, SCREEN_W, bot}))) { page_move_stop(); return; }   /* a desktop window */
    g_bot = bot;
    g_last = g_close ? (SDL_Rect){0, 0, SCREEN_W, bot} : g_tile;
    mv_start(&g_m, MV_PAGE, g_close ? 160 : 190, 80);
}

static void put(SDL_Renderer *r, SDL_Texture *t, SDL_Rect q, Uint8 a) {
    SDL_SetTextureBlendMode(t, a < 255 ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
    SDL_SetTextureAlphaMod(t, a);
    SDL_RenderCopy(r, t, &q, &q);
}

static int mix(int a, int b, float k) { return (int)((float)a + (float)(b - a) * k + 0.5f); }

int page_move_draw(SDL_Renderer *r, SDL_Color ground, int whole, SDL_Rect *out) {
    const SDL_Rect all = {0, 0, SCREEN_W, g_bot};
    if (!page_move_on()) { page_move_stop(); return 0; }
    float t = mv_at(&g_m), e = motion_ease(t), k = g_close ? 1 - e : e;
    SDL_Texture *was = still_tex(r);
    if (!was) { page_move_stop(); return 0; }
    out[0] = all;
    if (mv_level() == 1) {
        put(r, g_now, all, 255);
        put(r, was, all, (Uint8)(255 * (1 - t)));
        return 1;
    }
    SDL_Texture *under = g_close ? g_now : was, *page = g_close ? was : g_now;
    /* close to the tile the two melt into each other */
    float f = g_close ? 1 - (t - 0.3f) / 0.55f : t / 0.22f;
    Uint8 a = (Uint8)(255 * (f < 0 ? 0 : f > 1 ? 1 : f));
    SDL_Rect w = {mix(g_tile.x, 0, k), mix(g_tile.y, 0, k), mix(g_tile.w, SCREEN_W, k), mix(g_tile.h, g_bot, k)};
    SDL_Rect o = {w.x - GAP, w.y - GAP, w.w + 2 * GAP, w.h + 2 * GAP}, d;
    SDL_UnionRect(&o, &g_last, &d);
    SDL_IntersectRect(&d, &all, &d);
    SDL_IntersectRect(&w, &all, &w);
    g_last = o;
    if (whole) d = all;
    /* around the window: the page under it, and the air */
    const SDL_Rect s[4] = {{d.x, d.y, d.w, w.y - d.y}, {d.x, w.y + w.h, d.w, d.y + d.h - w.y - w.h}, {d.x, w.y, w.x - d.x, w.h}, {w.x + w.w, w.y, d.x + d.w - w.x - w.w, w.h}};
    const int rad = k < 0.4f ? 20 : k < 0.75f ? 12 : 0;   /* few sizes: each is a picture that is kept */
    ground.a = a;
    for (int i = 0; i < 4; ++i) {
        mv_clip_t c;
        if (s[i].w < 1 || s[i].h < 1 || !mv_clip(r, s[i], &c)) continue;
        put(r, under, s[i], 255);
        if (a) draw_rrect(r, o.x, o.y, o.w, o.h, rad ? rad + GAP : 0, ground);
        mv_unclip(r, &c);
    }
    if (a < 255) put(r, under, w, 255);
    if (a) put(r, page, w, a);
    if (a && rad) dots_round(r, w, rad, ground);
    out[0] = d;
    return 1;
}
