/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* How a games tab is laid out: covers or a list of names. Until the user picks
 * one in the options (kept in <prefs dir>/game-view.tsv), a system without any
 * picture is a list and one with pictures is covers. */
typedef enum { GV_COVERS = 0, GV_LIST, GV_RECENTS, GV_PORTS } games_view_t;

games_view_t games_view_of(int tab_con);   /* a system index or WALL_TAB_* */
void         games_view_flip(int tab_con); /* covers <-> list, remembered */
void         games_view_invalidate(void);  /* after a rescan: look for pictures again */
