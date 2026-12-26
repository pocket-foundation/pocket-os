/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Full-screen cheats screen over the paused game (docs/ux/cheats.md §3–§7):
 * tabs all / on / mine, live search, options sheet, first-enable warning with a
 * "before cheats" save state, match picker and the own-code form. Both looks
 * (ui_console()). Data: cheat_store.c. */
#include <SDL.h>
#include "core/screen.h"

void games_cheats_new_session(void);   /* a game started: forget warnings / picks of the last one */
void games_cheats_open(const char *game_title, const char *core_name);
/* 0 = stay, 1 = back to the pause drawer, 2 = back to the game (MENU). */
int  games_cheats_on_action(app_ctx_t *ctx, input_action_t act);
void games_cheats_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *games_cheats_hint(void);
