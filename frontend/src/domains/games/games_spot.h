/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* "The spot": the picture of where the player stopped, written with the auto
 * save (<state>.thumb, 176 x 132, games_state.h). Baked once per size with
 * rounded corners and copied after that. */
#include <SDL.h>
#include "domains/games/games_library.h"

#define SPOT_STRIP_W 176   /* the focused game: as saved */
#define SPOT_STRIP_H 132
#define SPOT_W     88    /* rows: exactly half */
#define SPOT_H     66

/* Each draws the spot of `rom` at (x, y) and returns 1; 0 = there is none
 * (games_has_spot() is the caller's question). -1 = not read yet, next frame. */
int  games_spot_strip(SDL_Renderer *r, const game_rom_t *rom, int x, int y, int rest);   /* 176 x 132; read only at rest */
/* The same picture filling q (cut at the sides), its corners in the colour around it; 0 = none, or not read yet. */
int  games_spot_fill(SDL_Renderer *r, const game_rom_t *rom, SDL_Rect q, int rad, SDL_Color ground, int rest);
int  games_spot_small(SDL_Renderer *r, const game_rom_t *rom, int x, int y);   /* 88 x 66 */
void games_spot_begin_frame(void);   /* at most one small picture is read per frame */
void games_spot_flush(void);
/* Copies a texture whose corners (radius rad) carry alpha: only the bands with
 * corners are blended, the middle is a plain copy. */
void games_corner_copy(SDL_Renderer *r, SDL_Texture *t, int x, int y, int w, int h, int rad, int flat_bottom);
