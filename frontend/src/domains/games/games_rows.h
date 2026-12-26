/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Games as rows, in both interfaces: recents (a picture of the spot, two
 * lines) and the list of names. */
#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"
#include "domains/games/games_view.h"
#include "domains/games/games_wall.h"

/* Whole rows in view (a page). */
int  games_rows_page(games_view_t v);
void games_rows_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, games_view_t v, int tab_con,
                       const wall_ref_t *refs, int n, int sel);
