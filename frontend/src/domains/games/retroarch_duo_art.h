/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What PocketOS draws around and over a game with two screens (retroarch_duo.h): the strip on the left that says which
 * screen is on, and the pen. Painted into plain memory when it changes; retroarch_paint.c copies it into the page. */
#include "domains/games/retroarch_duo.h"
#include "core/font.h"

#include <SDL.h>
#include <stdint.h>

enum { DUO_DOTS_Y0 = 288, DUO_DOTS_Y1 = 480 };   /* the rows of the strip with the two screens in dots */
#define DUO_PEN 64   /* the pen's picture: 64 x 64, ARGB, the pen in its middle */

void            ra_duo_words(font_ctx_t *font, SDL_Renderer *r);   /* the letters, once; until then the strip has none */
/* DUO_X x DUO_FH, opaque. src: the game's picture (w x h, both screens), the dots take its colours; NULL = they keep them.
 * all, some: count up with every change of the whole strip, of the rows with the dots. */
const uint32_t *ra_duo_strip(const duo_look_t *l, const uint32_t *src, unsigned w, unsigned h, unsigned *all, unsigned *some);
const uint32_t *ra_duo_pen(int down);
