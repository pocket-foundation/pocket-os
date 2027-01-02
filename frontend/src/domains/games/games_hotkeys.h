/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* In-game shortcuts (Knulli / Batocera style): pocket-inputd turns modifier +
 * button into ACT_GK_* while a game plays (docs/brick-pro-hardware.md "In-game
 * shortcuts"). Pause and quit are handled by game_overlay_screen.c; the rest here:
 * a new quick save, load the newest one, reset, fast
 * forward while held (games_ff.h); rewind opens its film strip (games_rewind.h). The music chords (modifier + R1 / L2 / R2) work on every screen
 * and are handled before any screen: shell/shell_music.c. */
#include <SDL.h>
#include "core/screen.h"
#include "domains/games/games_state.h"

void games_hk_action(app_ctx_t *ctx, input_action_t act);
/* Every frame a game is loaded, before retroarch_tick. playing = not paused.
 * Keeps a moment for rewind; a held fast forward ends when the game pauses.
 * Returns 1 when the core must not run this frame (a reset waits for its save). */
int  games_hk_frame(int playing);
/* Reset, from the shortcut or the menu: first the spot is saved as "before reset"; if that
 * can't be done nothing is reset, and only a new reset goes on without it. 1 = done at once, 0 = waiting for the card, or refused. */
int  games_hk_reset(app_ctx_t *ctx);
int  games_hk_reset_waiting(void);
/* Every finished save / load: 0 = not about a reset, 1 = handled (no reset), 2 = the game was reset. */
int  games_hk_state_event(app_ctx_t *ctx, const gst_event_t *ev);
void games_hk_rewound(void);       /* the game went back to an earlier moment */
void games_hk_session_begin(void);   /* a game was started */
void games_hk_session_end(void);   /* game quit: rewind buffer freed, fast forward off */
