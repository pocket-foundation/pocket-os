/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include <math.h>

/* Flat SDL2 primitives. Rounded shapes are anti-aliased (core/draw.c): solid
 * spans via SDL_RenderFillRect, only corner-arc edge pixels are blended, so
 * they are cheap on the device's software renderer. Every rounded call blends
 * (SDL_BLENDMODE_BLEND) and restores the previous draw blend mode. */

static inline void draw_rect(SDL_Renderer *r, int x, int y, int w, int h, SDL_Color c) {
    if (w <= 0 || h <= 0) return;
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_Rect rc = {x, y, w, h};
    SDL_RenderFillRect(r, &rc);
}

/* AA filled rounded rect; rad is clamped to min(w, h) / 2 (pills, discs). */
void draw_rrect(SDL_Renderer *r, int x, int y, int w, int h, int rad, SDL_Color c);
/* AA hollow rounded ring of `thick` px inside (x, y, w, h); interior untouched.
 * Inner corner radius is rad - thick. */
void draw_ring(SDL_Renderer *r, int x, int y, int w, int h, int rad, int thick, SDL_Color c);
/* AA filled circle of diameter d centred on (cx, cy). */
void draw_disc(SDL_Renderer *r, int cx, int cy, int d, SDL_Color c);
/* Destroys the cached AA corner textures (call before SDL_DestroyRenderer). */
void draw_shutdown(void);
/* Focus suppression (documented in core/kb.h): nesting counter checked by every
 * focus-drawing helper (kb_key*, kb_focus_*, kb_pic_rect). Implemented in draw.c so these inline helpers can see it. */
void kb_focus_suppress(int on);
void kb_focus_suppress_reset(void);
int  kb_focus_suppressed(void);
/* Filled triangle (SDL_RenderGeometry; edges are not AA). */
void draw_tri(SDL_Renderer *r, float x0, float y0, float x1, float y1,
              float x2, float y2, SDL_Color c);

static inline void draw_outline(SDL_Renderer *r, int x, int y, int w, int h, int thick, SDL_Color c) {
    draw_rect(r, x, y, w, thick, c);
    draw_rect(r, x, y + h - thick, w, thick, c);
    draw_rect(r, x, y, thick, h, c);
    draw_rect(r, x + w - thick, y, thick, h, c);
}

/* Rounded rect with a bw-px border (border budget: overlay panels, video frame).
 * Opaque fills only: the fill is drawn over a full border-coloured shape. */
static inline void draw_rrect_bordered(SDL_Renderer *r, int x, int y, int w, int h, int rad,
                                       int bw, SDL_Color fill, SDL_Color border) {
    if (fill.a < 255) {
        draw_ring(r, x, y, w, h, rad, bw, border);
    } else {
        draw_rrect(r, x, y, w, h, rad, border);
    }
    draw_rrect(r, x + bw, y + bw, w - 2 * bw, h - 2 * bw, rad > bw ? rad - bw : 0, fill);
}

static inline void draw_hline(SDL_Renderer *r, int x, int y, int w, SDL_Color c) {
    draw_rect(r, x, y, w, 1, c);
}

/* Flat rounded stepped bar (track + fill, optional notch mark). */
static inline void draw_step_bar(SDL_Renderer *r, int x, int y, int w, int h,
                                 int val, int max_val, int notch_val,
                                 SDL_Color track, SDL_Color fill, SDL_Color notch_col) {
    int rad = h / 2;
    draw_rrect(r, x, y, w, h, rad, track);
    if (max_val > 0 && val > 0) {
        int fw = (val * w) / max_val;
        if (fw > w) fw = w;
        if (fw < h) fw = h;
        draw_rrect(r, x, y, fw, h, rad, fill);
    }
    if (notch_val > 0 && notch_val < max_val) {
        int nx = x + (notch_val * w) / max_val;
        draw_rect(r, nx - 1, y - 3, 3, h + 6, notch_col);
    }
}
