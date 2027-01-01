/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pieces of the players in the new Console UI kept as pictures: a film draws the screen 24 to 60 times a second, so its
 * title, time and keys are drawn once per change and copied in between. */
#include "domains/media/media_dots.h"
#include "core/fun.h"
#include "core/ui.h"

#include <string.h>

typedef struct { SDL_Texture *t; SDL_Renderer *r; Uint64 h; int w, hgt; } slot_t;
static slot_t g_s[MD_SLOTS];

static Uint64 hash(Uint64 h, const void *p, size_t n) {
    for (const unsigned char *b = p; n--; ++b) h = (h ^ *b) * 1099511628211ull;
    return h;
}

/* Only the corners are blended: a see-through copy of the whole tile is slow over a film. */
static void copy(SDL_Renderer *r, SDL_Texture *t, SDL_Rect d, int round) {
    const int c = 22;
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    if (!round || d.h < 2 * c) { SDL_RenderCopy(r, t, NULL, &d); return; }
    SDL_Rect part[3] = {{c, 0, d.w - 2 * c, d.h}, {0, c, c, d.h - 2 * c}, {d.w - c, c, c, d.h - 2 * c}};
    for (int i = 0; i < 3; ++i) { SDL_Rect to = {d.x + part[i].x, d.y + part[i].y, part[i].w, part[i].h}; SDL_RenderCopy(r, t, &part[i], &to); }
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < 4; ++i) {
        SDL_Rect s = {i & 1 ? d.w - c : 0, i & 2 ? d.h - c : 0, c, c}, to = {d.x + s.x, d.y + s.y, c, c};
        SDL_RenderCopy(r, t, &s, &to);
    }
}

void md_baked(const dk_t *k, int slot, SDL_Rect dst, int round, const void *key, size_t n, md_draw_fn draw, void *u) {
    slot_t *s = &g_s[slot];
    int px = ui_px(100);
    Uint64 h = hash(hash(hash(1469598103934665603ull, key, n), &px, sizeof(px)), &k->th->surface, sizeof(k->th->surface));
    h = hash(h, &k->th->text, sizeof(k->th->text));
    if (!s->t || s->r != k->r || s->h != h || s->w != dst.w || s->hgt != dst.h) {
        if (s->t && s->r == k->r) SDL_DestroyTexture(s->t);
        SDL_BlendMode bm;
        fun_target_t sv;
        SDL_Color bg = k->th->bg;
        bg.a = round ? 0 : 255;
        SDL_GetRenderDrawBlendMode(k->r, &bm);
        s->t = fun_target_begin(k->r, dst.w, dst.h, bg, &sv);
        if (s->t) {
            SDL_SetRenderDrawBlendMode(k->r, SDL_BLENDMODE_BLEND);
            draw(k, -dst.x, -dst.y, key, u);
            fun_target_end(k->r, &sv);
        }
        SDL_SetRenderDrawBlendMode(k->r, bm);
        s->r = k->r; s->h = h; s->w = dst.w; s->hgt = dst.h;
    }
    if (s->t) copy(k->r, s->t, dst, round); else draw(k, 0, 0, key, u);   /* no render targets: in place */
}

void md_bake_shutdown(void) {
    for (int i = 0; i < MD_SLOTS; ++i) if (g_s[i].t) SDL_DestroyTexture(g_s[i].t);
    memset(g_s, 0, sizeof(g_s));
}
