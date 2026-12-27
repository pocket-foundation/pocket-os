/* SPDX-License-Identifier: AGPL-3.0-only */
/* Keeps the last frame as a texture (still.h). */
#include "core/still.h"
#include "core/types.h"

static SDL_Texture  *g_t;
static SDL_Renderer *g_r;
static int           g_want;

void still_want(void) { g_want = 1; }

void still_free(void) {
    if (g_t) SDL_DestroyTexture(g_t);
    g_t = NULL;
    g_want = 0;
}

void still_frame(SDL_Renderer *r) {
    if (!g_want) return;
    still_free();
    if (!SDL_RenderGetWindow(r)) still_now(r);   /* desktop window: nothing to read back after a present */
}

void still_now(SDL_Renderer *r) {
    still_free();
    void *px; int pitch;
    /* no alpha in the format: faded as a whole it takes SDL's fast path */
    if (!(g_t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H))) return;
    if (SDL_LockTexture(g_t, NULL, &px, &pitch) != 0) { still_free(); return; }
    int bad = SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_RGB888, px, pitch);
    SDL_UnlockTexture(g_t);
    if (bad) { still_free(); return; }
    g_r = r;
}

SDL_Texture *still_tex(SDL_Renderer *r) { return g_r == r ? g_t : NULL; }

int still_draw(SDL_Renderer *r, Uint8 a) {
    SDL_Texture *t = still_tex(r);
    if (!t) return 0;
    SDL_SetTextureBlendMode(t, a < 255 ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
    SDL_SetTextureAlphaMod(t, a);
    SDL_RenderCopy(r, t, NULL, NULL);
    return 1;
}
