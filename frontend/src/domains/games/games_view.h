/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* How a games tab is laid out: covers, a list of names or one big picture at a time (games_big.h). Until the user picks
 * one in the options (kept in <prefs dir>/game-view.tsv), a system without any
 * picture is a list and one with pictures is covers. */
typedef enum { GV_COVERS = 0, GV_LIST, GV_BIG, GV_RECENTS, GV_PORTS } games_view_t;

games_view_t games_view_of(int tab_con);   /* a system index or WALL_TAB_* */
void         games_view_set(int tab_con, games_view_t v);   /* GV_COVERS, GV_LIST or GV_BIG, remembered */
int          games_view_pics(int tab_con);   /* that list has any picture (kept) */
void         games_view_invalidate(void);  /* after a rescan: look for pictures again */
