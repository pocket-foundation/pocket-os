/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* "about this game" (Y on a wall, A in Play Time): its play record first, then
 * everything else known, to read; A starts it. The rows are copied on open. */
#include "core/screen.h"
#include "domains/games/games_library.h"
#include "domains/games/games_stats.h"

void        games_about_open(const game_rom_t *rom);
void        games_about_open_stat(const game_stat_t *g);   /* also a game that is gone from the card */
void        games_about_close(void);   /* before the library is read again */
int         games_about_is_open(void);
int         games_about_on_action(input_action_t act);     /* 1 = start games_about_path() (it closed) */
const char *games_about_path(void);
void        games_about_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *games_about_hint(void);
