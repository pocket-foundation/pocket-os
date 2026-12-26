/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Play time per local day, beside playtime.tsv: <SD1>/.pocketos/playdays.tsv
 *   tz<TAB>POSIX time zone the days were counted in last (for pocket-webd)
 *   since<TAB>YYYYMMDD           the first day that was counted
 *   g<TAB>n<TAB>folder<TAB>path  a game, as in playtime.tsv
 *   d<TAB>YYYYMMDD<TAB>n:seconds n:seconds ...
 * A second belongs to the day the clock showed while it was played: a later time
 * zone change moves nothing. With the clock not set only the totals grow, so the
 * total can be larger than the sum of the days. Bounded: past DAYS_MAX entries
 * the oldest days go and `since` moves up. Read, counted and saved by
 * games_time.c, which owns the timing; this file is only the table. */
#include <stdio.h>

#define DAYS_MAX 20000          /* games x days: two years of 27 games every single day */

/* Days are numbers since 1970-01-01 here; 0 = no day (the clock is not set). */
int  games_days_today(void);
int  games_days_ymd(int day);                    /* 20261226 */
int  games_days_from_ymd(int ymd);               /* 0 = not a date */

int  games_days_load(const char *path);          /* 0 read or not there, -1 = can't be read */
void games_days_write(FILE *f);
int  games_days_add(int day, const char *folder, const char *rel, long long secs);   /* 1 = changed */
void games_days_forget(const char *folder, const char *rel);
void games_days_clear(void);

int  games_days_since(void);                     /* the first counted day, 0 = none yet */
/* Seconds of each day from..from+n-1 into out; folder NULL = every game. Returns their sum. */
long long games_days_range(const char *folder, const char *rel, int from, int n, long long *out);
