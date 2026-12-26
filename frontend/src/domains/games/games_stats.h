/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The numbers of the play-time screens, worked out when asked from what is in
 * memory (games_time.h, games_days.h, games_marks.h): no file is read, nothing
 * runs in the background. pocket-webd answers the same from the same files
 * (games.rs); scripts/test-playtime.sh checks that both agree. */
#include "domains/games/games_library.h"

#define STATS_WEEK 7   /* "last 7 days": the last 7 local days, today included */

typedef struct {
    long long total;          /* every second ever counted; can be more than the sum of the days */
    long long today, week;    /* 0 while the clock is not set */
    int  clock;               /* 0 = the clock is not set: no days */
    int  day0;                /* first counted local day, YYYYMMDD; 0 = none yet */
    int  span;                /* days from day0 to today, both counted, at most 7; 0 = none */
    int  games, finished;     /* games with a minute or more; finished marks */
} game_sums_t;
void games_stats_sums(game_sums_t *s);

/* Seconds of the n local days that end today, oldest first (rel NULL = all games). Returns
 * their sum; all 0 while the clock is not set. */
long long games_stats_days(const char *folder, const char *rel, int n, long long *out);

typedef enum { STATS_MOST = 0, STATS_LAST, STATS_DONE } stats_sort_t;
typedef struct {
    const char *folder, *rel;   /* who: valid until the numbers change */
    const game_rom_t *rom;      /* NULL = not on the card any more */
    char title[96];             /* the library's, else from the file name */
    long long secs, first, last, done_when, done_secs;
    int  plays, done;
} game_stat_t;
/* Most played, last played (no date: last, by time), finished (newest first; no date: last).
 * The first two hold games with a minute or more. *out is malloc'd; returns the count. */
int games_stats_list(stats_sort_t sort, game_stat_t **out);
/* Removes one game's time, days and finished mark (a game that is gone). 0 = saved. */
int games_stats_forget(const char *folder, const char *rel);
