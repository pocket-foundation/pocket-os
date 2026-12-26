/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Rewind with a film strip (user decision 2026-12-26; NES, SNES, Mega Drive, GB, GBC and GBA only, on by default). While one of these
 * games plays, every two seconds (large states: four) its state and picture are kept, about the last three minutes, in memory only.
 * Modifier + left stops the game and shows the moments: the chosen one large, the others in a strip under it. A plays on
 * from there (what came after it is dropped), B goes back to now: the running game is not touched before A. */
#include <SDL.h>
#include "core/screen.h"

enum { RWS_STAY = 0, RWS_BACK, RWS_PLAY };   /* what an action did: still choosing, back to now, plays from the moment */

void games_rw_begin(const char *folder);     /* a game of that system starts */
void games_rw_end(void);                     /* it was left: the memory goes back */
void games_rw_frame(void);                   /* every played frame, before the core runs */
int  games_rw_open(app_ctx_t *ctx);          /* 1 = the strip is open; else a toast said why not */
int  games_rw_action(app_ctx_t *ctx, input_action_t act);
void games_rw_close(void);                   /* the strip's pictures go, the moments stay */
void games_rw_render(app_ctx_t *ctx, SDL_Renderer *r);
