/* SPDX-License-Identifier: AGPL-3.0-only */
/* Reader page-turn slide (see ebook_turn.h). */
#include "domains/ebook/ebook_turn.h"
#include "domains/ebook/ebook_priv.h"
#include "domains/ebook/ebook_doc.h"
#include "core/motion.h"

static input_action_t g_act = ACT_NONE;
static SDL_Texture   *g_tex, *g_new;   /* the page left, the page arriving */
static motion_t       g_mo;
static int            g_dir, g_live, g_fresh;   /* g_fresh: the slide's clock starts at the first shown frame */

static int turn_key(input_action_t a) {
    return a == ACT_LEFT || a == ACT_RIGHT || a == ACT_UP || a == ACT_DOWN || a == ACT_CONFIRM ||
           a == ACT_L1 || a == ACT_R1 || a == ACT_L2 || a == ACT_R2;
}

/* Reading position as one ordered number (chapter, page). */
static long sig(const book_t *b) {
    if (b->is_epub) return ed_is_open() ? (long)ed_chapter_idx() * 100000L + ed_page_idx() : 0;
    return b->cur_page;
}

int eb_turn_defer(input_action_t act) {
    if (!turn_key(act) || motion_level() >= 2) return 0;
    g_act = act;
    return 1;
}

void eb_turn_cancel(void) { g_act = ACT_NONE; }

static void drop(void) {
    if (g_tex) SDL_DestroyTexture(g_tex);
    if (g_new) SDL_DestroyTexture(g_new);
    g_tex = g_new = NULL;
    g_live = 0;
}

static SDL_Texture *snap(app_ctx_t *ctx, SDL_Renderer *r, eb_body_fn body) {
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, SCREEN_W, SCREEN_H);
    if (!t) return NULL;
    SDL_Texture *prev = SDL_GetRenderTarget(r);
    SDL_SetRenderTarget(r, t);
    SDL_Color bg, fg, mu;   /* opaque paper: bands the body leaves to the screen fill stay covered */
    eb_paper_colors(app_theme(ctx), &bg, &fg, &mu);
    SDL_SetRenderDrawColor(r, bg.r, bg.g, bg.b, 255);
    SDL_RenderClear(r);
    body(ctx, r);
    SDL_SetRenderTarget(r, prev);
    return t;
}

void eb_turn_prepare(app_ctx_t *ctx, SDL_Renderer *r, eb_body_fn body) {
    if (g_act == ACT_NONE) return;
    input_action_t act = g_act;
    g_act = ACT_NONE;
    if (eb_open_idx < 0 || eb_open_idx >= eb_book_cnt) return;
    book_t *b = &eb_books[eb_open_idx];
    drop();
    g_tex = snap(ctx, r, body);   /* the page still on screen */
    long s0 = sig(b);
    eb_read_action(ctx, b, act);
    long s1 = sig(b);
    if (!g_tex || s1 == s0) { drop(); return; }
    if (motion_level() == 0 && !(g_new = snap(ctx, r, body))) { drop(); return; }   /* the page arriving */
    g_dir = s1 > s0 ? 1 : -1;
    g_live = 1;
    g_fresh = 1;
}

void eb_turn_overlay(SDL_Renderer *r, int top, int bot) {
    if (!g_live) return;
    if (g_fresh) { g_fresh = 0; motion_set(&g_mo, 0); motion_to(&g_mo, 1, MO_TURN); }
    float p = motion_get(&g_mo);
    if (!motion_running(&g_mo) || p >= 1.0f) { drop(); return; }
    SDL_Rect src = {0, top, SCREEN_W, bot - top}, dst = src;
    if (motion_level() == 1) {   /* reduced: the old page fades out in place */
        SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(g_tex, (Uint8)(255 * (1.0f - p)));
    } else {
        SDL_SetTextureAlphaMod(g_tex, 255);
        SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_NONE);
        if (g_new) SDL_SetTextureBlendMode(g_new, SDL_BLENDMODE_NONE);
        dst.x = (int)(-g_dir * SCREEN_W * p);
    }
    SDL_RenderSetClipRect(r, &src);
    SDL_RenderCopy(r, g_tex, &src, &dst);
    if (g_new && motion_level() == 0) {   /* the new page follows the old one in */
        SDL_Rect nd = dst;
        nd.x = dst.x + g_dir * SCREEN_W;
        SDL_RenderCopy(r, g_new, &src, &nd);
    }
    SDL_RenderSetClipRect(r, NULL);
}
