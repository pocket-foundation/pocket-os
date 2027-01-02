/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* A game picture of the cpu, scaled into a page of the panel (retroarch_direct.c decides where).
 *
 * Helper threads do most of it. In a heavy game they do all of it, later: the core works on its next frame
 * meanwhile, and the page waits for them in the queue of fbdev_pan.c, as it waits for the gpu in other games.
 * The picture must not change until they are done: ra_paint_wait() before anything writes to it or frees it. */
#include "domains/games/retroarch_duo.h"
#include <SDL.h>
#include <stdint.h>

/* wipe: also what lies around the picture, and the maps. later: return at once. */
void   ra_paint(uint8_t *base, int stride, int fw, int fh, const uint32_t *src, unsigned w, unsigned h,
                SDL_Rect d, int bezel, int wipe, int later);
/* A console with two screens (retroarch_duo.h): src holds both, one below the other. strip: what stands left of them, NULL = the page has it already; dots: only its rows with the dots. */
void   ra_paint_duo(uint8_t *base, int stride, const uint32_t *src, unsigned w, unsigned h, const duo_look_t *look, const uint32_t *strip, int dots, int maps, int later);
void   ra_paint_plain(uint32_t *px, int fw, int fh, const uint32_t *src, unsigned w, unsigned h, SDL_Rect d, int bezel);   /* d.w = 0: two screens */
int    ra_paint_hud(void);              /* a hud (retroarch_direct_hud) goes into the page */
void   ra_paint_hud_over(uint8_t *base, int stride, int fh);
int    ra_paint_can_wait(void);         /* the helper is there, and no hud goes over the picture */
void   ra_paint_wait(void);             /* until nobody reads the picture any more; cheap when that is so */
void  *ra_paint_fence(void);            /* the last picture; for another thread */
int    ra_paint_fence_wait(void *fence);   /* 0 = not one of ours */
Uint64 ra_paint_took(void);             /* us from start to end of the last one the helper did */
