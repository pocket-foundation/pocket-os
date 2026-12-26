/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/screen.h"

/* Save-state slot grid inside the pause drawer (auto + 5 manual slots, 2 x 3 cells with
 * thumbnails). Files and the worker thread: games_state.c. */

void        games_slots_open(int save_mode);
void        games_slots_close(void);               /* frees the thumbnail textures */
/* 0 = stay, 1 = back to the game menu, 2 = resume the game. */
int         games_slots_on_action(app_ctx_t *ctx, input_action_t act);
void        games_slots_render(app_ctx_t *ctx, SDL_Renderer *r, char *help, size_t hcap);
const char *games_slots_hint(void);
