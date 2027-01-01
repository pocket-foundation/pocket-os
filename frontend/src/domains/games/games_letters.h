/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The a to z strip of the games walls: L2 / R2 step through the first letters
 * that exist (a tap wraps, a held key runs and stops at the ends) while the
 * strip shows where you are; it leaves 1.2 s after the last step. */
#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"
#include "core/types.h"
#include "domains/games/games_wall.h"

#define GAMES_LETTERS_MIN 12   /* a list this short needs no letters */

/* L2 / R2 pressed: the game to focus. */
int  games_letters_press(const wall_ref_t *refs, int n, int sel, input_action_t act);
/* Every frame: the game to focus while the key is held, else sel. */
int  games_letters_tick(const wall_ref_t *refs, int n, int sel);
int  games_letters_shown(void);
int  games_letters_bucket(const wall_ref_t *ref);   /* 0 = #, 1..26 = a..z, 27 = # after z */
void games_letters_hide(void);
/* The strip over x .. x + w, centred on cy. */
void games_letters_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int w, int cy);
