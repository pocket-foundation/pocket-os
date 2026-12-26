/* SPDX-License-Identifier: AGPL-3.0-only */
/* Control Center frames without redrawing what does not change (cc_draw.c).
 * Drawing the screen beneath (focus suppressed), the veil over it (a ~700 k
 * pixel blend, ~9 ms) and the panel every frame cost 20-45 ms a frame on the
 * A133P: the open / close slide and focus moves ran at 20-30 fps.
 *  - At rest: the veiled screen and the empty panel are read back once and
 *    copied each frame; the content is drawn over them. Redrawn once a second
 *    when no tween runs (clock, music position beneath; a refresh mid-move
 *    cost a 40-60 ms frame).
 *  - Opening: the frame still holds the screen as last shown; it is read back
 *    before anything is drawn (the screen is not drawn again). Closing: the
 *    screen kept at the last rest refresh (at most a second old). Each frame
 *    fades the kept screen to this frame's veil (one pass, SDL's blend
 *    arithmetic); the first frame draws the panel and reads it back, later
 *    ones fade only around it and copy it, slid (its rounded corners keep the
 *    pixels of that first frame). The screen beneath may show its focus under
 *    the veil while the panel rises (the rest backdrop hides it).
 * Opening never shortcuts over a playing game (its frames bypass the UI frame).
 * Never while a video plays, over a playing game (a paused game's drawer is a
 * still UI frame: kept), over the notification list,
 * or for another screen or theme. A still fullscreen screen (the reader) is
 * kept too, all SCREEN_H rows: the veil stops at KB_CONTENT_H as drawn live,
 * so the rows below it are copied unveiled. POCKETOS_FULL_FRAMES=1 (dev) turns it off.
 * Everything is freed when the Control Center closes. */
#include "shell/shell_priv.h"
#include "domains/media/media_session.h"
#include "domains/games/game_overlay_screen.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/prof.h"
#include "core/ui.h"

#include <stdlib.h>
#include <string.h>

#define CC_BD_MS 1000
#define VEIL_H KB_CONTENT_H   /* the veil stops at the hint bar, fullscreen too */

static SDL_Renderer  *g_r;
static SDL_Texture   *g_bd;          /* streaming, rows [0, BD_H): rest backdrop or this frame's fade */
static int            g_bd_rest;     /* g_bd holds the rest backdrop */
static const theme_t *g_th;
static int            g_dom = -1, g_used;
static Uint32         g_bd_t;
static Uint8         *g_clean;       /* the screen beneath, no veil (animation) */
static SDL_Texture   *g_panel;       /* streaming: the drawn panel (cc_panel_rect size) */
static int            g_clean_ok, g_panel_ok;
static int            BD_H;   /* rows kept: KB_CONTENT_H, or SCREEN_H for a fullscreen screen (set per frame) */

static int bd_h(const app_ctx_t *ctx) { return (ctx->fullscreen || ui_console()) ? SCREEN_H : KB_CONTENT_H; }
/* Live content beneath (a playing game, a video) can't be kept; a still fullscreen screen
 * (the reader, a paused game's drawer) can. */
static int live(const app_ctx_t *ctx) { (void)ctx; return media_session_video_active() || game_overlay_playing(); }

static int off(void) {
    static int o = -1;
    if (o < 0) o = getenv("POCKETOS_FULL_FRAMES") != NULL;
    return o;
}

static int usable(const app_ctx_t *ctx) {
    return !live(ctx) && !ctx->notif_open && !off() && BD_H == bd_h(ctx) &&
           g_th == app_theme(ctx) && g_dom == (int)ctx->current;
}

static void free_anim(void) {
    free(g_clean);
    g_clean = NULL;
    if (g_panel) SDL_DestroyTexture(g_panel);
    g_panel = NULL;
    g_clean_ok = g_panel_ok = 0;
}

static void free_all(void) {
    free_anim();
    if (g_bd) SDL_DestroyTexture(g_bd);
    g_bd = NULL;
    g_bd_rest = 0;
}

void cc_backdrop_anim_start(void) { g_panel_ok = 0; }
int  cc_backdrop_panel_kept(void) { return g_used && cc_anim_state(NULL, NULL) == 2; }
int  cc_backdrop_used(void) { return g_used; }

static int ensure_bd(SDL_Renderer *r) {
    if (g_bd) return 1;
    g_bd = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
    if (g_bd) SDL_SetTextureBlendMode(g_bd, SDL_BLENDMODE_NONE);
    return g_bd != NULL;
}

/* The kept screen under this frame's veil, in rect q of g_bd (locked at px). */
static void fade_rect(Uint8 *px, int pitch, SDL_Rect q, unsigned inva, const unsigned pre[3]) {
    for (int y = q.y; y < q.y + q.h; ++y) {
        const Uint8 *s = g_clean + ((size_t)y * SCREEN_W + (size_t)q.x) * 4;
        Uint8 *d = px + (size_t)y * (size_t)pitch + (size_t)q.x * 4;
        if (y >= VEIL_H) { memcpy(d, s, (size_t)q.w * 4); continue; }   /* fullscreen: below the veil */
        for (int i = 0; i < q.w * 4; i += 4) {
            unsigned b = s[i] * inva + pre[0], g = s[i + 1] * inva + pre[1], rr = s[i + 2] * inva + pre[2];
            d[i] = (Uint8)((b + 1 + (b >> 8)) >> 8);
            d[i + 1] = (Uint8)((g + 1 + (g >> 8)) >> 8);
            d[i + 2] = (Uint8)((rr + 1 + (rr >> 8)) >> 8);
            d[i + 3] = 255;
        }
    }
}

/* Up to 4 rects of rows [0, BD_H) the panel (dy lower) leaves visible. */
static int around_panel(int dy, SDL_Rect out[4]) {
    SDL_Rect pr = cc_panel_rect();
    int y0 = pr.y + dy, y1 = y0 + pr.h, n = 0;
    if (y0 > BD_H) y0 = BD_H;
    if (y1 > BD_H) y1 = BD_H;
    if (y0 > 0) out[n++] = (SDL_Rect){0, 0, SCREEN_W, y0};
    if (y1 > y0 && pr.x > 0) out[n++] = (SDL_Rect){0, y0, pr.x, y1 - y0};
    if (y1 > y0 && pr.x + pr.w < SCREEN_W) out[n++] = (SDL_Rect){pr.x + pr.w, y0, SCREEN_W - pr.x - pr.w, y1 - y0};
    if (y1 < BD_H) out[n++] = (SDL_Rect){0, y1, SCREEN_W, BD_H - y1};
    return n;
}

static int fade_draw(SDL_Renderer *r, const theme_t *th, float p, int dy, int all) {
    void *px;
    int pitch;
    if (SDL_LockTexture(g_bd, NULL, &px, &pitch) != 0) return 0;
    g_bd_rest = 0;
    unsigned a = (unsigned)(th->veil.a * p), inva = 255 - a;
    unsigned pre[3] = {th->veil.b * a, th->veil.g * a, th->veil.r * a};
    SDL_Rect q[4];
    int n = all ? 1 : around_panel(dy, q);
    if (all) q[0] = (SDL_Rect){0, 0, SCREEN_W, BD_H};
    for (int i = 0; i < n; ++i) fade_rect((Uint8 *)px, pitch, q[i], inva, pre);
    SDL_UnlockTexture(g_bd);
    for (int i = 0; i < n; ++i) SDL_RenderCopy(r, g_bd, &q[i], &q[i]);
    return 1;
}

int cc_backdrop_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    g_used = 0;
    float p;
    int dy, st = cc_anim_state(&p, &dy);
    if (g_r != r) { free_all(); g_r = r; }
    /* Closed without the slide (the screenshot tile): "at rest" is stale until
     * shell_render_quick_sheet notices, and the kept veil + empty panel must not show. */
    if (st == 2 && !ctx->quick_open) st = 0;
    if (st == 0) { if (g_bd || g_clean || g_panel) free_all(); return 0; }
    if (BD_H != bd_h(ctx)) { free_anim(); g_bd_rest = 0; BD_H = bd_h(ctx); }   /* fullscreen changed: keep again */
    if (st == 1 && !g_clean_ok && ctx->quick_open && !game_overlay_playing()) {   /* opening: the last frame shown */
        g_th = app_theme(ctx); g_dom = (int)ctx->current;
        cc_backdrop_keep_clean(ctx, r);
    }
    if (!usable(ctx)) return 0;
    SDL_Rect q = {0, 0, SCREEN_W, BD_H};
    if (st == 1) {
        if (!g_clean_ok || !ensure_bd(r) || !fade_draw(r, app_theme(ctx), p, dy, !g_panel_ok)) return 0;
    } else {
        if (g_panel) { SDL_DestroyTexture(g_panel); g_panel = NULL; g_panel_ok = 0; }   /* the panel is up */
        if (!g_bd_rest || (SDL_GetTicks() - g_bd_t >= CC_BD_MS && !motion_active())) return 0;   /* not mid-move */
        SDL_RenderCopy(r, g_bd, &q, &q);   /* the texture is SCREEN_H tall; only BD_H rows are kept */
    }
    g_used = 1;
    prof_mark("cc:backdrop");
    return 1;
}

/* At rest, veil and empty panel just drawn: keep rows [0, BD_H). */
void cc_backdrop_keep(app_ctx_t *ctx, SDL_Renderer *r) {
    float p;
    int dy;
    if (cc_anim_state(&p, &dy) != 2 || !ctx->quick_open || r != g_r || off() || live(ctx) || ctx->notif_open ||
        BD_H != bd_h(ctx) || !ensure_bd(r))
        return;
    void *px;
    int pitch;
    if (SDL_LockTexture(g_bd, NULL, &px, &pitch) != 0) return;
    SDL_Rect q = {0, 0, SCREEN_W, BD_H};
    g_bd_rest = SDL_RenderReadPixels(r, &q, SDL_PIXELFORMAT_ARGB8888, px, pitch) == 0;
    SDL_UnlockTexture(g_bd);
    g_th = app_theme(ctx); g_dom = (int)ctx->current; g_bd_t = SDL_GetTicks();
}

/* The screen beneath, no veil: on opening, and at each rest refresh (closing). */
void cc_backdrop_keep_clean(app_ctx_t *ctx, SDL_Renderer *r) {
    if (r != g_r || off() || live(ctx) || ctx->notif_open) return;
    BD_H = bd_h(ctx);
    if (!g_clean) g_clean = malloc((size_t)SCREEN_W * 4 * SCREEN_H);
    if (!g_clean) return;
    SDL_Rect q = {0, 0, SCREEN_W, BD_H};
    g_clean_ok = SDL_RenderReadPixels(r, &q, SDL_PIXELFORMAT_ARGB8888, g_clean, SCREEN_W * 4) == 0;
    g_th = app_theme(ctx); g_dom = (int)ctx->current;
    g_bd_rest = 0;
}

static int corner_rows(SDL_Rect pr) {
    int rr = ui_m()->panel_r + 1;
    return rr * 2 > pr.h ? pr.h / 2 : rr;
}

/* ... and the panel just drawn (dy lower), read back. */
void cc_backdrop_keep_panel(app_ctx_t *ctx, SDL_Renderer *r, int dy) {
    if (!g_used || !g_clean_ok || g_panel_ok || r != g_r || !usable(ctx)) return;
    SDL_Rect pr = cc_panel_rect();
    if (!g_panel) g_panel = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, pr.w, pr.h);
    if (!g_panel) return;
    SDL_SetTextureBlendMode(g_panel, SDL_BLENDMODE_NONE);
    void *px;
    int pitch;
    if (SDL_LockTexture(g_panel, NULL, &px, &pitch) != 0) return;
    SDL_Rect q = {pr.x, pr.y + dy, pr.w, pr.h};
    g_panel_ok = SDL_RenderReadPixels(r, &q, SDL_PIXELFORMAT_ARGB8888, px, pitch) == 0;
    /* Rounded corners: outside the radius is what was beneath on this frame;
     * make it transparent (the strips holding the corners are blended). */
    int rr = corner_rows(pr);
    float R = (float)ui_m()->panel_r;
    for (int y = 0; y < pr.h; ++y) {
        if (y >= rr && y < pr.h - rr) { y = pr.h - rr - 1; continue; }
        Uint8 *row = (Uint8 *)px + (size_t)y * (size_t)pitch;
        float cy = y < rr ? R - (y + 0.5f) : (y + 0.5f) - (pr.h - R);
        for (int x = 0; x < pr.w; ++x) {
            float cx = x < pr.w / 2 ? R - (x + 0.5f) : (x + 0.5f) - (pr.w - R);
            row[x * 4 + 3] = (cx > 0 && cy > 0 && cx * cx + cy * cy > (R + 0.5f) * (R + 0.5f)) ? 0 : 255;
        }
    }
    SDL_UnlockTexture(g_panel);
}

/* Opening / closing with the kept pixels: the panel, dy lower. */
int cc_backdrop_slide(app_ctx_t *ctx, SDL_Renderer *r, int dy) {
    (void)ctx;
    if (!g_used || !g_panel_ok) return 0;
    SDL_Rect pr = cc_panel_rect();
    int rr = corner_rows(pr);
    SDL_Rect top = {0, 0, pr.w, rr}, body = {0, rr, pr.w, pr.h - 2 * rr}, bot = {0, pr.h - rr, pr.w, rr};
    SDL_Rect dt = {pr.x, pr.y + dy, pr.w, rr}, db = {pr.x, pr.y + dy + rr, pr.w, pr.h - 2 * rr},
             dbo = {pr.x, pr.y + dy + pr.h - rr, pr.w, rr};
    SDL_SetTextureBlendMode(g_panel, SDL_BLENDMODE_BLEND);   /* only the corner rows */
    SDL_RenderCopy(r, g_panel, &top, &dt);
    SDL_RenderCopy(r, g_panel, &bot, &dbo);
    SDL_SetTextureBlendMode(g_panel, SDL_BLENDMODE_NONE);
    SDL_RenderCopy(r, g_panel, &body, &db);
    prof_mark("cc:slide");
    return 1;
}

/* The hint bar over a kept frame. Console's bar is glass: the labels the frame
 * held would show through the new ones, so the wallpaper goes under it again. */
void shell_repaint_hintbar(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_console()) {
        const SDL_Rect bar = {0, SCREEN_H - HINTBAR_H, SCREEN_W, HINTBAR_H};
        SDL_RenderSetClipRect(r, &bar);
        draw_rect(r, bar.x, bar.y, bar.w, bar.h, app_theme(ctx)->bg);
        shell_render_wallpaper(ctx, r, ctx->current != DOMAIN_HOME);
        SDL_RenderSetClipRect(r, NULL);
    }
    shell_render_hintbar(ctx, r);
}
