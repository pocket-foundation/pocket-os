/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Which games have saves, without a stat per game: one folder read of
 * <files>/states/<system>/ per system gives every auto save with its time and
 * the used slots (names: games_state.h). Drives the continue marks,
 * "saved 2 h ago", A's "continue" and the save counts. Old flat
 * states/<rom>.state.auto files are not looked at. */
#include <stddef.h>
#include <time.h>
#include "domains/games/games_library.h"

/* Forget everything: after a rescan, a finished save, a game that ended. */
void     games_saves_invalidate(void);
/* +1 per invalidate: keys what was worked out from the index. */
unsigned games_saves_gen(void);
/* Time of the auto save state of `rom` (0 = none). */
time_t   games_saved_at(const game_rom_t *rom);
/* Save states the game has: slots 1..5 and quick saves. */
int      games_saved_slots(const game_rom_t *rom);
/* The auto save's picture file (<state>.thumb); it may not exist. */
void     games_saves_thumb_path(const game_rom_t *rom, char *out, size_t cap);
