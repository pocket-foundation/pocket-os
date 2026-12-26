/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Play time of each game: <SD1>/.pocketos/playtime.tsv, "system folder<TAB>path
 * inside that folder<TAB>seconds<TAB>plays<TAB>first played<TAB>last played"
 * (unix times, 0 = the clock was not set). Counted only while the game runs:
 * not in the pause menu, not asleep. Incognito counts nothing, and a start of
 * under 10 seconds is not a play. Written on pause, save state and quit; there
 * is no timer that writes to the card. The same seconds per local day are in
 * games_days.h, saved together with these. */
#include "domains/games/games_library.h"

typedef struct { long long secs, first, last; int plays; } game_time_t;

/* Reads the file again (games_lib_rescan). */
void games_time_load(void);
/* What was counted for a game, NULL = nothing. */
const game_time_t *games_time_of(const game_rom_t *rom);
unsigned games_time_rev(void);      /* bumps when a number changes: cheap cache key */

/* ---- the running game ---- */
void games_time_begin(const game_rom_t *rom);
void games_time_tick(int playing);  /* every loop; a pause saves in the background */
void games_time_save(void);         /* in the background */
void games_time_end(void);          /* the game quits: saved when this returns */
void games_time_shutdown(void);

/* A port ran for secs seconds outside the UI (path = its script). */
void games_time_add(const char *path, long long secs);
/* One game's record goes, also of a game that is gone from the card. */
void games_time_forget(const char *folder, const char *rel);
int  games_time_ready(void);        /* read, and no game runs */
/* Every record, for games_stats.c; get: 0 = nothing counted. */
int  games_time_count(void);
void games_time_at(int i, const char **folder, const char **rel, game_time_t *t);
int  games_time_get(const char *folder, const char *rel, game_time_t *t);
/* Forgets every number, days too, never the finished marks (settings > clear history, core/recents.h). */
void games_time_clear(void);

/* ---- words ---- */
void games_time_text(long long secs, char *out, size_t cap);   /* "3 h 20 min", "" under a minute */
void games_day_text(time_t when, char *out, size_t cap);       /* "today", "12 dec", "12 dec 2025"; "" = the clock was not set */
