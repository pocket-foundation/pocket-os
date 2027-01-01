/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* "Big picture", the third way to look at a system (games_view.h, docs/games-browser-mock.html 3): one large cover in the
 * middle, the ones beside it darker, its name and facts below, and a line of all games by letter that says where you are.
 * Nothing on this page changes a moment after the focus arrived: a cover that is not read yet is a plain tile. */
#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"
#include "domains/games/games_wall.h"

#define GAMES_BIG_JUMP 10   /* Up / Down */
#define GAMES_BIG_H   424   /* the new look: how tall a cover may be there */

void games_big_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab, const wall_ref_t *refs, int n, int sel, int rest);
/* For the page of the new look (games_dots_big.c): reads the covers near sel; which game stands in the middle, also between two. */
float games_big_near(SDL_Renderer *r, const theme_t *th, int tab, const wall_ref_t *refs, int n, int sel);
int  games_big_card(const game_rom_t *rom, SDL_Texture **t, int *w, int *h);   /* 1 = looked for; *t NULL then: it has none */
void games_big_tick(void);       /* another page is up: gives the covers back after a while */
void games_big_shutdown(void);   /* before the renderer goes, or a game takes the memory */
