/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* "Refresh" on the games shelf: looks for new and removed games while you watch. A tile like the other apps; A starts it and
 * it stays on the shelf: each system in turn while a thread reads its folders (which also makes the scan itself quick), then
 * the library is read anew and the page says what changed. */
#include "core/dkit.h"
#include "core/screen.h"

void games_refresh_start(void);
int  games_refresh_active(void);                 /* reading, or its result is still on the page */
int  games_refresh_busy(void);                   /* reading */
int  games_refresh_tick(void);                   /* once a frame; 1 = read the library anew now, then games_refresh_done() */
void games_refresh_done(void);
void games_refresh_action(input_action_t act);   /* B stops it or puts the result away; any other button only does the latter */
void games_refresh_now(app_ctx_t *ctx, void (*again)(void));   /* from the Y menu: again() reads the library anew, a toast says what changed */
void games_refresh_cancel(void);                 /* Games was left */
void games_refresh_shutdown(void);
const char *games_refresh_hint(void);
int  games_refresh_state(int con);               /* of a system's tile while reading: 0 not yet, 1 now, 2 done */
void games_refresh_words(char *out, size_t cap); /* "Reading Game Boy", "2 new games, 1 is gone", or what the tile is for */
void games_refresh_ring(const dk_t *k, int cx, int cy, int rad, int dot, SDL_Color on, SDL_Color off, SDL_Color head);
void games_refresh_panel(app_ctx_t *ctx, SDL_Renderer *r);   /* Classic UI: over the shelf */
