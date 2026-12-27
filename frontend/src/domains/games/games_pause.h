/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/screen.h"

/* Returns 0 = stay paused, 1 = resume game, 2 = quit game, 3 = open the music app, 4 = another game (games_reel_switch_ref) */
enum { GP_STAY = 0, GP_RESUME, GP_QUIT, GP_MUSIC_APP, GP_SWITCH };
int  games_pause_on_action(app_ctx_t *ctx, input_action_t act);
void games_pause_reset_cursor(void);
/* The side button in a game: straight to Switch game; from_play: B there goes back into the game, not to the menu.
 * 0 = no other game was played. */
int  games_pause_switch(int from_play);
int  games_pause_switching(void);   /* Switch game is shown */
/* Frees the drawer's baked stage (play resumed, game quit, shutdown). */
void games_pause_release(void);
void games_pause_render(app_ctx_t *ctx, SDL_Renderer *r,
                        const char *con_tag, SDL_Color brand, const char *game_title);
/* Partial frames (screen_vtable_t.damage): while the main drawer list is up
 * and only it, its help line or the hint changed, those rects (shell_partial.c). */
int  games_pause_damage(app_ctx_t *ctx, SDL_Rect *out);
const char *games_pause_hint(void); /* hint-bar text for the pause drawer and its sub-views */
void        games_pause_set_core(const char *core_so); /* emulator name for the drawer header */
