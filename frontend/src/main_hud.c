/* SPDX-License-Identifier: AGPL-3.0-only */
#include "main_hud.h"
#include "platform/fbdev_hud.h"
#include "domains/games/game_overlay_screen.h"

#include <stdint.h>

#define HUD_X0 28    /* the achievement card; widest toast: x 172..852 (modern), 62..962 (console); OSD 232..792 */
#define HUD_X1 968

static int band(SDL_Surface *surf, int fw, int fh, int *h, int *x1) {
    *h = SHELL_HUD_H < fh ? SHELL_HUD_H : fh;
    *x1 = HUD_X1 < fw ? HUD_X1 : fw;
    return surf && *h <= surf->h && *x1 <= surf->w;
}

/* The part of the band that holds something. */
static SDL_Rect used(const SDL_Surface *surf, int h) {
    int x0 = surf->w, x1 = -1, y0 = h, y1 = -1;
    for (int y = 0; y < h; ++y) {
        const uint32_t *s = (const uint32_t *)((const uint8_t *)surf->pixels + (size_t)y * (size_t)surf->pitch);
        int a = 0, b = surf->w - 1;
        while (a <= b && !(s[a] >> 24)) ++a;
        if (a > b) continue;
        while (!(s[b] >> 24)) --b;
        if (a < x0) x0 = a;
        if (b > x1) x1 = b;
        if (y < y0) y0 = y;
        y1 = y;
    }
    return (SDL_Rect){x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

static void clear(SDL_Renderer *r, int w, int h) {
    SDL_Rect rc = {0, 0, w, h};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);   /* transparent: only the panels get alpha */
    SDL_RenderFillRect(r, &rc);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

/* On its own layer it is drawn only when it changes, and the game's pages know nothing of it. */
static int on_layer(app_ctx_t *shell, SDL_Renderer *r, SDL_Surface *surf, int h, int hud, int mark) {
    static Uint32 last;
    static int shown;
    if (!hud && !mark) { fbhud_hide(); shown = 0; return 1; }
    Uint32 now = (hud ? shell_hud_stamp(shell) : 0) * 31u + (Uint32)mark;
    if (shown && now == last) return 1;
    clear(r, surf->w, h);
    if (mark) game_overlay_mark(shell, r);
    if (hud) shell_render_hud(shell, r);
    SDL_RenderFlush(r);
    SDL_Rect rc = used(surf, h);
    if (rc.w <= 0) { fbhud_hide(); shown = 0; return 1; }   /* faded out */
    shown = fbhud_show(surf, rc);
    last = now;
    return shown;
}

int main_hud_prepare(app_ctx_t *shell, SDL_Renderer *r, SDL_Surface *surf, int fw, int fh, int want) {
    int h = 0, x1;
    game_overlay_direct_hud(NULL, 0, 0, 0, 0);
    int ok = want && shell && r && band(surf, fw, fh, &h, &x1), hud = ok && shell_hud_active(shell);
    if (fbhud_can() && on_layer(shell, r, surf, h, hud, ok ? game_overlay_mark(shell, NULL) : 0)) {
        game_overlay_mark_layer(1);
        return 0;
    }
    game_overlay_mark_layer(0);
    int card = ok && game_overlay_card(shell, NULL);
    if (!hud && !card) return 0;
    clear(r, surf->w, h);
    if (card) game_overlay_card(shell, r);
    if (hud) shell_render_hud(shell, r);
    SDL_RenderFlush(r);
    /* Panels are opaque inside; only their anti-aliased rim is partly
     * transparent, and the game pixels under it may be stale, so the rim is
     * cut at half alpha instead of blended. */
    game_overlay_direct_hud((const uint32_t *)surf->pixels, surf->pitch / 4, h, HUD_X0, x1);
    return 1;
}

void main_hud_copy(SDL_Surface *surf, void *mem, int stride, int fw, int fh) {
    int h, x1;
    if (!mem || !band(surf, fw, fh, &h, &x1)) return;
    for (int y = 0; y < h; ++y) {
        const uint32_t *s = (const uint32_t *)((const uint8_t *)surf->pixels + (size_t)y * (size_t)surf->pitch);
        uint32_t *d = (uint32_t *)((uint8_t *)mem + (size_t)y * (size_t)stride);
        for (int x = HUD_X0; x < x1; ++x)
            if (s[x] >= 0x80000000u) d[x] = s[x] | 0xFF000000u;
    }
}
