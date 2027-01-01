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

SDL_Texture *still_take(SDL_Renderer *r, SDL_Rect q) {
    void *px; int pitch;
    /* no alpha in the format: faded as a whole it takes SDL's fast path */
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, q.w, q.h);
    if (!t) return NULL;
    int bad = SDL_LockTexture(t, NULL, &px, &pitch);
    if (!bad) {
        bad = SDL_RenderReadPixels(r, &q, SDL_PIXELFORMAT_RGB888, px, pitch);
        SDL_UnlockTexture(t);
    }
    if (bad) { SDL_DestroyTexture(t); return NULL; }
    return t;
}

void still_now(SDL_Renderer *r) {
    still_free();
    g_t = still_take(r, (SDL_Rect){0, 0, SCREEN_W, SCREEN_H});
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
