/* SPDX-License-Identifier: AGPL-3.0-only */
/* A menu that rises from behind the hint bar and sinks back (moves.h). When it closes its rows are gone already, so the
 * panel is kept as a picture, only from the press that may close it until it is out of sight (110 ms). */
#include "core/dkit.h"
#include "core/dots.h"
#include "core/motion.h"
#include "core/moves.h"
#include "core/still.h"
#include "core/types.h"

#define FROM 110   /* px below its place it starts */

static mv_t         g_in, g_out;
static SDL_Rect     g_q;
static unsigned     g_shown, g_cut;   /* the frames it was drawn in last, and a question */
static SDL_Texture *g_pic;
static int          g_sinks;

void mv_sheet_free(void) {
    if (g_pic) SDL_DestroyTexture(g_pic);
    g_pic = NULL;
    g_sinks = 0;
    g_out.dur = 0;
}

void mv_sheet_begin(SDL_Renderer *r, SDL_Rect q, mv_clip_t *c) {
    unsigned now = motion_frames();
    if (g_shown < now - 1 && mv_pressed()) mv_start(&g_in, MV_MENU, 160, 0);
    g_shown = now;
    g_q = q;
    int dy = mv_on(&g_in) ? (int)((float)FROM * (1 - motion_ease(mv_at(&g_in))) + 0.5f) : 0;
    c->had = -1;
    if (!dy) return;
    SDL_RenderGetClipRect(r, &c->was);
    c->had = SDL_RenderIsClipEnabled(r);
    SDL_RenderSetViewport(r, &(SDL_Rect){0, dy, SCREEN_W, SCREEN_H});
    SDL_Rect q0 = {0, 0, SCREEN_W, DK_BOT};
    if (c->had && !SDL_IntersectRect(&q0, &c->was, &q0)) q0 = (SDL_Rect){0, 0, 0, 0};
    q0.y -= dy;
    SDL_RenderSetClipRect(r, &q0);
}

void mv_sheet_end(SDL_Renderer *r, const mv_clip_t *c) {
    if (c->had < 0) return;
    SDL_RenderSetViewport(r, NULL);
    mv_unclip(r, c);
}

void mv_sheet_cut(void) { g_cut = motion_frames(); }
int  mv_sheet_sinks(void) { return g_pic != NULL; }

void mv_sheet_before(SDL_Renderer *r) {
    input_action_t a = mv_act();
    if (g_shown != motion_frames() - 1 || !mv_pressed() || mv_level() || a == ACT_UP || a == ACT_DOWN || a == ACT_LEFT || a == ACT_RIGHT) return;
    mv_sheet_free();
    if (!SDL_RenderGetWindow(r)) g_pic = still_take(r, g_q);
}

void mv_sheet_after(SDL_Renderer *r, SDL_Color ground, int ok) {
    if (!g_pic) return;
    unsigned now = motion_frames();
    if (!ok || g_shown == now || g_cut == now) { mv_sheet_free(); return; }
    if (!g_sinks) g_sinks = mv_start(&g_out, MV_MENU, 110, 0);
    if (!mv_on(&g_out)) { mv_sheet_free(); return; }
    SDL_Rect q = g_q;
    mv_clip_t c;
    q.y += (int)((float)(q.h + 10) * motion_ease(mv_at(&g_out)) + 0.5f);
    if (!mv_clip(r, (SDL_Rect){0, 0, SCREEN_W, DK_BOT}, &c)) return;
    SDL_SetTextureBlendMode(g_pic, SDL_BLENDMODE_NONE);
    SDL_RenderCopy(r, g_pic, NULL, &q);
    dots_round(r, q, 24, ground);
    mv_unclip(r, &c);
}
