/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <stddef.h>

/* Small bounded reader for ES-DE gamelist.xml (no XML library).
 * Handles <game ...> blocks, entities (&amp; &lt; &gt; &quot; &apos; &#N; &#xN;),
 * CDATA, comments between games and missing fields. Reads at most 4 MB. */

typedef struct {
    char path[512];                 /* raw <path> (usually "./Sub/Game.zip") */
    char name[128];
    char image[512];                /* <cover>, else <image>, <thumbnail>, <marquee> */
    char genre[48];                 /* first part of <genre>, lower case ("role playing game") */
    char dev[64], pub[64];          /* <developer>, <publisher> (libretro-database via the scraper) */
    char players[12];               /* <players>: "1", "1-4" */
    int  year;                      /* <releasedate> year, 0 = none */
    int  favorite, hidden, playcount;
    unsigned long long lastplayed;  /* digits of <lastplayed> (20240131T120000 -> 20240131120000) */
} gamelist_entry_t;

typedef void (*gamelist_cb)(const gamelist_entry_t *e, void *ud);

/* Calls `cb` for every <game>. Returns the number of games read, or -1 if unreadable. */
int games_gamelist_parse(const char *file, gamelist_cb cb, void *ud);
