/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pictures of save states, a small texture cache (games_thumbs.h). */
#include "domains/games/games_thumbs.h"
#include "core/dev_mode.h"
#include "core/motion.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N_KEEP    32
#define PER_FRAME 4
#define HDR       16
#define PX        (GTHUMB_W * GTHUMB_H)

static struct { uint64_t key; SDL_Texture *tex; unsigned used; int mark; } g_c[N_KEEP];   /* key 0 = free */
static unsigned g_tick;
static int      g_left = -1;   /* reads left in this frame, -1 = no limit */

void games_thumbs_begin(void) { g_left = dev_snapshot_active() ? -1 : PER_FRAME; }
void games_thumbs_end(void) { g_left = -1; }

void games_thumbs_flush(void) {
    for (int i = 0; i < N_KEEP; ++i) {
        if (g_c[i].tex) SDL_DestroyTexture(g_c[i].tex);
        memset(&g_c[i], 0, sizeof(g_c[i]));
    }
}

static uint64_t key_of(const char *s) {
    uint64_t h = 1469598103934665603ull;
    for (; *s; ++s) h = (h ^ (unsigned char)*s) * 1099511628211ull;
    return h ? h : 1;
}

static SDL_Texture *load(SDL_Renderer *r, const char *state_path, int *mark) {
    char p[700];
    *mark = 0;
    if (snprintf(p, sizeof(p), "%s.thumb", state_path) >= (int)sizeof(p)) return NULL;
    FILE *fp = fopen(p, "rb");
    if (!fp) return NULL;
    uint8_t   h[HDR];
    uint16_t *px = malloc(PX * 2);
    int ok = px && fread(h, 1, HDR, fp) == HDR && memcmp(h, "PSTH", 4) == 0 && (h[4] | h[5] << 8) == GTHUMB_W &&
             (h[6] | h[7] << 8) == GTHUMB_H && fread(px, 2, PX, fp) == PX;
    fclose(fp);
    SDL_Texture *t = ok ? SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STATIC, GTHUMB_W, GTHUMB_H) : NULL;
    if (t) SDL_UpdateTexture(t, NULL, px, GTHUMB_W * 2);
    free(px);
    *mark = ok && h[8] == 'C';
    return t;
}

SDL_Texture *games_thumb(SDL_Renderer *r, const char *state_path, int *mark, int *wait) {
    uint64_t k = key_of(state_path);
    int at = 0;
    if (wait) *wait = 0;
    if (mark) *mark = 0;
    ++g_tick;
    for (int i = 0; i < N_KEEP; ++i) {
        if (g_c[i].key == k) {
            g_c[i].used = g_tick;
            if (mark) *mark = g_c[i].mark;
            return g_c[i].tex;
        }
        if (g_c[i].used < g_c[at].used) at = i;
    }
    if (g_left == 0) { if (wait) *wait = 1; motion_poke(); return NULL; }
    if (g_left > 0) --g_left;
    if (g_c[at].tex) SDL_DestroyTexture(g_c[at].tex);
    g_c[at].tex = load(r, state_path, &g_c[at].mark);
    g_c[at].key = k;
    g_c[at].used = g_tick;
    if (mark) *mark = g_c[at].mark;
    return g_c[at].tex;
}
