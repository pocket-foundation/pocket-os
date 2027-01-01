/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The tiles of the first page of Games in the new look and how the cursor goes through them (games_dots_move.c); drawn by
 * games_dots_shelf.c. */
#include "domains/games/games_dots.h"

typedef struct { short tab, row, x, w; } gd_box_t;   /* x, w: sixteenths of the screen */
typedef struct { gd_box_t b[WALL_TABS]; int n, rows; } gd_shelf_t;
const gd_shelf_t *gd_shelf(void);
int gd_shelf_at(int tab);      /* its tile */
void gd_shelf_page(int tab, int close);            /* what A opened grows out of its tile; B: back into it */
int  gd_shelf_damage(int tab, SDL_Rect *out);      /* while only the fill moves */
