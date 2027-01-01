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
#include "core/ui.h"
#include "core/moves.h"
#include "domains/settings/settings_screen.h"

#include <stdio.h>
#include <stdlib.h>

#define PARTIAL_MAX_MS 300
#define PARTIAL_PAGE_MS 10000   /* "Check the controls": it says itself what changed, only the clock and battery wait */

static int            g_prev_clean, g_prev_dom = -1, g_prev_fs;
static SDL_Rect       g_dmg[SCREEN_DAMAGE_MAX + 1];   /* this frame's partial rects */
static int            g_dmg_n;
static int            g_came;     /* this frame came through shell_partial_frame() */

/* What this frame drew, for the framebuffer blit (fbdev_blit_dirty): the
 * partial rects, or NULL = the whole frame (any other path draws it all). */
void shell_damage_reset(void) {   /* start of every frame */
    g_dmg_n = 0;
    if (!g_came) g_prev_clean = 0;   /* the last one was drawn by something else (lock screen, power dialog): its pixels are not the screen's */
    g_came = 0;
}
void shell_damage_set(const SDL_Rect *q, int n) { for (g_dmg_n = 0; g_dmg_n < n; ++g_dmg_n) g_dmg[g_dmg_n] = q[g_dmg_n]; }
const SDL_Rect *shell_frame_damage(int *n) { *n = g_dmg_n; return g_dmg_n ? g_dmg : NULL; }
/* A skipped frame (the lock screen, unchanged): the surface keeps last frame's
 * pixels, so the blit has one unchanged pixel to look at. */
void shell_damage_none(void) { g_dmg[0] = (SDL_Rect){0, 0, 1, 1}; g_dmg_n = 1; }
static const theme_t *g_prev_th;
static Uint32         g_last_full;

/* Only the screen is drawn this frame, on a target that keeps its pixels. */
static int clean_frame(app_ctx_t *ctx, SDL_Renderer *r, int moving) {
    return !moving && !mv_sheet_sinks() && !lock_active() && !ctx->quick_open && !cc_close_animating() &&
           !clock_prompt_open() && !lock_setup_open() && !switcher_open() && !shell_overlay_visible(ctx) &&
           SDL_RenderGetWindow(r) == NULL && SDL_GetRenderTarget(r) == NULL;
}

int shell_full_frames(void) {
    static int full = -1;
    if (full < 0) full = getenv("POCKETOS_FULL_FRAMES") != NULL;
    return full;
}

static unsigned bar_sig(app_ctx_t *ctx, const screen_vtable_t *vt) {
    char s[256];
    unsigned h = 2166136261u;
    const char *hint = vt && vt->hint_text ? vt->hint_text(ctx) : NULL, *meta = vt && vt->hint_meta ? vt->hint_meta(ctx) : NULL;
    snprintf(s, sizeof(s), "%s|%s", hint ? hint : "", meta ? meta : "");
    for (const char *p = s; *p; ++p) h = (h ^ (unsigned char)*p) * 16777619u;
    return h;
}

int shell_partial_frame(app_ctx_t *ctx, SDL_Renderer *r, int moving) {
    const theme_t *th = app_theme(ctx);
    const screen_vtable_t *vt = ctx->screens[ctx->current];
    Uint32 now = motion_now();
    g_came = 1;
    int clean = !shell_full_frames() && clean_frame(ctx, r, moving);
    int ok = clean && g_prev_clean && g_prev_dom == (int)ctx->current && g_prev_th == th && g_prev_fs == ctx->fullscreen &&
             (ctx->fullscreen || now - g_last_full < (settings_plain_bg() ? PARTIAL_PAGE_MS : PARTIAL_MAX_MS)) && vt && vt->damage && vt->render;
    SDL_Rect d[SCREEN_DAMAGE_MAX];
    int n = 0;
    if (ok) {
        n = vt->damage(ctx, d);
        if (n > SCREEN_DAMAGE_MAX) n = SCREEN_DAMAGE_MAX;
        for (int i = 0; i < n; ++i) if (d[i].w <= 0 || d[i].h <= 0) n = 0;
        ok = n > 0;
    }
    static unsigned bar_was;   /* the hint bar says something else for another tile */
    unsigned bar = ctx->fullscreen ? 0 : bar_sig(ctx, vt), other = bar != bar_was;
    bar_was = bar;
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
    if (other) {
        shell_bar(ctx, r, 0);
        g_dmg[n++] = (SDL_Rect){0, SCREEN_H - HINTBAR_H, SCREEN_W, HINTBAR_H};
    }
    g_dmg_n = n;
    return 1;
}

/* Toast / OSD timing for the idle wait (main_wait.c): 0 while one slides in or
 * out (full frame rate), else ms until the next edge (fade-out start, end), -1 none. */
int shell_hud_wait_ms(const app_ctx_t *ctx) {
    Uint32 now = motion_now();
    int best = -1;
    if (osd_is_active(&ctx->osd)) best = (int)(ctx->osd.until_ms - now);
    const toast_state_t *t = &ctx->toast;
    if (t->msg[0] && (Sint32)(t->until_ms - now) > 0) {
        Uint32 age = now - t->start_ms, left = t->until_ms - now, in = motion_level() == 0 ? MO_POP : MO_TOAST, out = ui_dots() ? TOAST_BAR_MS : MO_TOAST;
        if (motion_level() < 2 && (age < in || left <= out || now - t->nudge_ms < TOAST_NUDGE_MS)) return 0;
        int next = (int)(motion_level() < 2 ? left - out : left);
        if (best < 0 || next < best) best = next;
    }
    return best;
}
