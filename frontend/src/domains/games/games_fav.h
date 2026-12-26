/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Favorites made on the device (X on a game): <SD1>/.pocketos/favorites.tsv,
 * "system folder<TAB>path inside that folder<TAB>1|0". A line wins over the
 * <favorite> of gamelist.xml, which is never written. */
#include "domains/games/games_library.h"
#include "domains/games/games_wall.h"

/* Puts the file's lines on the freshly scanned library (games_lib_rescan). */
void games_fav_apply(void);
/* Changes one game and saves; -1 = it could not be saved (nothing changed). */
int  games_fav_set(int con, int idx, int on);
/* The favorites tab, a to z over every system. The list stands still (a game
 * just removed keeps its place, so X undoes it) until games_fav_relist(). */
int  games_fav_collect(wall_ref_t *out, int cap);
void games_fav_relist(void);
/* 1 when that standing list has a game of this system. */
int  games_fav_lists(int con);
