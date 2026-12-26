/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* "Jump back in" (console ui systems shelf): the last game played, taken from
 * recent activity (core/recents.h) and found in the library. Only facts the
 * device has: the title, its system, "saved N ago" from the auto save state's
 * time, else "played N ago" from the history. No play time: nothing tracks it. */
#include <stddef.h>
#include <time.h>
#include "domains/games/games_library.h"
#include "domains/games/games_wall.h"

typedef struct {
    int  ok;            /* 0: nothing to jump back into (the card is not shown) */
    int  con, idx;      /* library position (valid until the next rescan) */
    int  saved;         /* 1: an auto save state exists ("resume") */
    char ago[32];       /* since the save, else since it was played: "2 h ago", "" = clock not set */
} games_jump_t;

/* Recomputed when recent activity changed or after games_jump_invalidate(). */
const games_jump_t *games_jump_get(void);
/* Games from recent activity, newest first (the store app left out): up to cap
 * library positions in out; returns how many. out may be NULL to count. */
int games_jump_recent(wall_ref_t *out, int cap);
/* After a library rescan (indices move). */
void games_jump_invalidate(void);
/* When a game was last played (recent activity), 0 = not in the history. */
time_t games_played_at(const char *path);
/* "2 h ago", "just now", "5 min ago", "3 d ago"; "" when the clock is unset. */
void games_ago(time_t when, char *out, size_t cap);
