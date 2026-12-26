/* SPDX-License-Identifier: AGPL-3.0-only */
/* Partial frames. On the device (and in snapshots) the UI draws with the
 * software renderer into one SDL_Surface that keeps its pixels between frames.
 * When nothing but the current screen is on show, and the screen's damage()
 * says the new frame differs from the last one only inside a rect (Home: a
 * focus move in the tile row), only that rect is cleared and drawn, clipped:
 * the same draw calls, so the same pixels, at a fraction of the cost.
 * Everything outside the rect (top band clock, hints, the continue card) is
 * at most PARTIAL_MAX_MS old: a full frame is forced after that. A fullscreen
 * screen has no bands: what lies outside its rects is its own business (the
 * paused game's drawer: its stage is baked and never changes).
 * damage() may give up to SCREEN_DAMAGE_MAX rects (the drawer, its help
 * line, the hint bar): each is cleared and the screen drawn once per rect,
 * clipped to it.
 * POCKETOS_FULL_FRAMES=1 (dev) turns this and the entry still off, to
 * compare pixels and timings against the plain path. */
#include "shell/shell_priv.h"
#include "core/draw.h"
#include "core/prof.h"
#include "core/motion.h"

#include <stdlib.h>

#define PARTIAL_MAX_MS 300

static int            g_prev_clean, g_prev_dom = -1, g_prev_fs;
static SDL_Rect       g_dmg[SCREEN_DAMAGE_MAX];   /* this frame's partial rects */
static int            g_dmg_n;

/* What this frame drew, for the framebuffer blit (fbdev_blit_dirty): the
 * partial rects, or NULL = the whole frame (any other path draws it all). */
void shell_damage_reset(void) { g_dmg_n = 0; }
const SDL_Rect *shell_frame_damage(int *n) { *n = g_dmg_n; return g_dmg_n ? g_dmg : NULL; }
/* A skipped frame (the lock screen, unchanged): the surface keeps last frame's
 * pixels, so the blit has one unchanged pixel to look at. */
void shell_damage_none(void) { g_dmg[0] = (SDL_Rect){0, 0, 1, 1}; g_dmg_n = 1; }
static const theme_t *g_prev_th;
static Uint32         g_last_full;

/* Only the screen is drawn this frame, on a target that keeps its pixels. */
static int clean_frame(app_ctx_t *ctx, SDL_Renderer *r, int moving) {
    return !moving && !lock_active() && !ctx->quick_open && !cc_close_animating() &&
           !clock_prompt_open() && !lock_setup_open() && !switcher_open() && !shell_overlay_visible(ctx) &&
           SDL_RenderGetWindow(r) == NULL && SDL_GetRenderTarget(r) == NULL;
}

int shell_partial_frame(app_ctx_t *ctx, SDL_Renderer *r, int moving) {
    const theme_t *th = app_theme(ctx);
    const screen_vtable_t *vt = ctx->screens[ctx->current];
    Uint32 now = SDL_GetTicks();
    static int full = -1;
    if (full < 0) full = getenv("POCKETOS_FULL_FRAMES") != NULL;
    int clean = !full && clean_frame(ctx, r, moving);
    int ok = clean && g_prev_clean && g_prev_dom == (int)ctx->current && g_prev_th == th && g_prev_fs == ctx->fullscreen &&
             (ctx->fullscreen || now - g_last_full < PARTIAL_MAX_MS) && vt && vt->damage && vt->render;
    SDL_Rect d[SCREEN_DAMAGE_MAX];
    int n = 0;
    if (ok) {
        n = vt->damage(ctx, d);
        if (n > SCREEN_DAMAGE_MAX) n = SCREEN_DAMAGE_MAX;
        for (int i = 0; i < n; ++i) if (d[i].w <= 0 || d[i].h <= 0) n = 0;
        ok = n > 0;
    }
    g_prev_clean = clean;
    g_prev_dom = (int)ctx->current;
    g_prev_th = th;
    g_prev_fs = ctx->fullscreen;
    if (!ok) { g_last_full = now; return 0; }
    SDL_RenderSetViewport(r, NULL);
    for (int i = 0; i < n; ++i) {
        kb_focus_suppress_reset();
        SDL_RenderSetClipRect(r, &d[i]);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(r, th->bg.r, th->bg.g, th->bg.b, 255);
        SDL_RenderFillRect(r, &d[i]);
        vt->render(ctx, r);
        g_dmg[i] = d[i];
    }
    prof_mark("screen");
    SDL_RenderSetClipRect(r, NULL);
    g_dmg_n = n;
    return 1;
}

/* Toast / OSD timing for the idle wait (main_wait.c): 0 while one slides in or
 * out (full frame rate), else ms until the next edge (fade-out start, end), -1 none. */
int shell_hud_wait_ms(const app_ctx_t *ctx) {
    Uint32 now = SDL_GetTicks();
    int best = -1;
    if (osd_is_active(&ctx->osd)) best = (int)(ctx->osd.until_ms - now);
    const toast_state_t *t = &ctx->toast;
    if (t->msg[0] && (Sint32)(t->until_ms - now) > 0) {
        Uint32 age = now - t->start_ms, left = t->until_ms - now, in = motion_level() == 0 ? MO_POP : MO_TOAST;
        if (motion_level() < 2 && (age < in || left <= MO_TOAST)) return 0;
        int next = (int)(motion_level() < 2 ? left - MO_TOAST : left);
        if (best < 0 || next < best) best = next;
    }
    return best;
}
