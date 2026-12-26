/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What the user said about a game: favorites.tsv (games_fav.h) and finished.tsv
 * in <SD1>/.pocketos. The web companion (pocket-webd, games.rs) changes them
 * too, so every change on either side is the same few steps under one lock,
 * marks.lock: read the file again, change one line, put the new file in place.
 * Nobody writes back a list it read earlier.
 * finished.tsv: "system folder<TAB>path inside it<TAB>unix time<TAB>play time in
 * seconds then" (time 0 = the clock was not set). Clearing the history keeps it. */
#include "domains/games/games_library.h"

typedef struct { const char *folder, *rel; long long when, secs; } game_done_t;

/* Sets the line of one game to `value` (what follows its two first fields), NULL = no line. 0 = saved. */
int games_marks_edit(const char *file, const char *folder, const char *rel, const char *value);
void games_marks_path(const char *file, char *out, size_t cap, int mk);

/* ---- finished ---- */
void games_done_apply(void);                       /* reads the file, flags the library (games_lib_rescan) */
int  games_done_set(const char *folder, const char *rel, int on);   /* works for a game that is gone too; 0 = saved */
const game_done_t *games_done_of(const char *folder, const char *rel);   /* NULL = not finished */
int  games_done_count(void);
const game_done_t *games_done_at(int i);
/* Home asks with a full path, before any scan: finished, and not played again since. */
int  games_done_path(const char *path, long long played);
unsigned games_marks_rev(void);                    /* bumps when a mark changes: cheap cache key */

/* A browser forgot games that are gone (forget.tsv, "folder<TAB>path"): their play time goes here,
 * the only writer of it. Done with games_time_load() and with every poll. */
void games_forget_apply(void);
/* A browser changed a file since it was read: read again (a stat; when a games screen opens). 1 = news. */
int  games_marks_poll(void);
