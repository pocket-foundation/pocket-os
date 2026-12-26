/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What this side and the web companion (pocket-webd, places.rs and presence.rs)
 * tell each other in small files:
 *   <SD1>/.pocketos/places.tsv  written by pocket-webd only: where a browser left
 *     a film or a book: "V|B<TAB>file<TAB>a<TAB>b<TAB>unix time" (film: seconds,
 *     length; book: chapter or page, permille of the whole).
 *   /tmp/pocket-ui.state        written here only, in RAM: incognito, the running
 *     game, and our process id (the file of a UI that is gone says nothing). */
#include <time.h>

/* Where a browser left it, when that is newer than `since` (what is known here). 1 = found. */
int  companion_place(char kind, const char *path, time_t since, int *a, int *b);
void companion_places_clear(void);        /* with the history (core/recents.c) */

void companion_tell_game(const char *folder, const char *rel);   /* NULL = none runs */
void companion_tell(void);                /* writes the file when something in it changed */
