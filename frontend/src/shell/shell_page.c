/* SPDX-License-Identifier: AGPL-3.0-only */
/* How one page follows another, and how the hint bar makes room for a message. A page opened from a tile grows out of it
 * (new Console UI, core/page_move.h); any other slides in 24 px and fades up, or comes band by band (core/fun.h). */
#include "shell/shell_priv.h"
#include "core/draw.h"
#include "core/fun.h"
#include "core/motion.h"
#include "core/moves.h"
#include "core/page_move.h"
#include "core/prof.h"

static motion_t g_push;
static int      g_dir = 1;
static int      g_full;   /* the last frame was full screen: no bar, nothing to grow from */

/* The new screen slides in from the side it comes from, pop slides back the other way. Bands stay put. Off when a game
 * or fullscreen video draws. Returns how far it is, 0..1. */
float shell_turn(app_ctx_t *ctx) {
    static int last_dom = -1, last_sp = 0;
    if ((int)ctx->current != last_dom) {
        fun_cancel();   /* a confirm pop never lands on the new screen */
        if (last_dom >= 0 && !ctx->fullscreen && !page_move_asked()) {
            g_dir = ctx->sp >= last_sp ? 1 : -1;
            fun_enter_start();   /* console, motion on: staggered entry instead of the slide */
            if (!fun_enter_active()) { motion_set(&g_push, 0.0f); motion_to(&g_push, 1.0f, MO_PUSH); }
        }
        last_dom = (int)ctx->current;
    }
    last_sp = ctx->sp;
    return ctx->fullscreen ? 1.0f : motion_progress(&g_push);
}

void shell_turn_shift(SDL_Renderer *r, float p) {
    if (p < 1.0f) SDL_RenderSetViewport(r, &(SDL_Rect){(int)(g_dir * motion_dx(MO_PUSH_DX) * (1.0f - p)), 0, SCREEN_W, SCREEN_H});
}

void shell_turn_veil(SDL_Renderer *r, const theme_t *th, float p, int top, int bot) {
    if (p >= 1.0f) return;
    SDL_RenderSetViewport(r, NULL);
    SDL_Color c = th->bg;
    c.a = (Uint8)(200.0f * (1.0f - p));
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    draw_rect(r, 0, top, SCREEN_W, bot - top, c);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}

/* A frame of a page on its way out of or into its tile: 1 = drawn. */
int shell_page_frame(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    const screen_vtable_t *vt = ctx->screens[ctx->current];
    int first = page_move_asked(), full = g_full;
    g_full = ctx->fullscreen;
    if (!first && !page_move_on()) { page_move_stop(); return 0; }
    if (full || ctx->fullscreen || shell_overlay_modal(ctx) || clock_prompt_open() || lock_setup_open()) { page_move_stop(); return 0; }
    if (first) {   /* the page as it will be, once; then only the window over it is drawn */
        SDL_SetRenderDrawColor(r, th->bg.r, th->bg.g, th->bg.b, 255);
        SDL_RenderClear(r);
        kb_focus_suppress_reset(); osk_frame_begin();
        if (!shell_bare(ctx)) shell_render_topbar(ctx, r);
        if (vt && vt->render) vt->render(ctx, r);
        if (ctx->fullscreen) { page_move_stop(); return 0; }   /* it turned out to be one */
        shell_bar(ctx, r, 0);
        kb_focus_suppress_reset();
        page_move_begin(r, shell_has_hintbar(ctx) ? SCREEN_H - HINTBAR_H : SCREEN_H);
        if (!page_move_on()) return 0;
        prof_mark("page:keep");
    }
    mv_sheet_free();
    SDL_Rect d[4];
    int over = shell_hud_active(ctx), n = page_move_draw(r, th->bg, first || over || shell_full_frames(), d);
    if (!n) return 0;
    if (over && !first) shell_bar(ctx, r, 0);
    prof_mark("page");
    shell_render_overlays(ctx, r);
    if (!first && !over && !shell_full_frames()) shell_damage_set(d, n);
    return 1;
}

/* The hint bar; a message pushes it down and out (core/osd.c), and it comes back. kept: over a kept frame with a bar. */
void shell_bar(app_ctx_t *ctx, SDL_Renderer *r, int kept) {
    int dy = shell_has_hintbar(ctx) && !ctx->fullscreen ? toast_bar_dy(&ctx->toast) : 0;
    if (dy) draw_rect(r, 0, SCREEN_H - HINTBAR_H, SCREEN_W, HINTBAR_H, app_theme(ctx)->bg);
    if (dy >= HINTBAR_H) return;
    if (dy) SDL_RenderSetViewport(r, &(SDL_Rect){0, dy, SCREEN_W, SCREEN_H});
    if (kept && !dy) shell_repaint_hintbar(ctx, r); else shell_render_hintbar(ctx, r);
    if (dy) SDL_RenderSetViewport(r, NULL);
}
