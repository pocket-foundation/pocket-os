/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Console ui wall pieces (games_wall_big.c, games_wall_detail.c). */
#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"
#include "domains/games/games_browse.h"
#include "domains/games/games_library.h"
#include "domains/games/games_wall.h"

#define GW_TOP   (games_browse_alone() ? 100 : 158)   /* first row / details panel top */
#define GW_CHIPS 116   /* centre line of the system chips row */
#define GW_X     408   /* games area, right of the panel */
#define GW_W     584

/* L1 / R1 system chips: the current one in its family tint with a dot, game counts. */
void games_wall_chips(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab);
/* Details panel of the focused game (left column, 352 x 524); name_sys: also say its system. */
void games_wall_detail(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const game_rom_t *rom, int name_sys, int rest);
/* Cover wall and ports shelf. */
int  games_wall_big_cols(int tab);
void games_wall_big_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab, const wall_ref_t *refs, int n, int sel);
