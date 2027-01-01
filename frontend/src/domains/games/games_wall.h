/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/screen.h"
#include "domains/games/games_library.h"

/* The games walls: tabs (recents, favorites, one per system with games, ports)
 * and what they list. games_browse.c moves through them; drawing is split by
 * interface: games_wall_big.c + games_wall_detail.c (console), games_wall_mod.c
 * + games_rail.c (modern), games_rows.c (lists of both). */

#define WALL_TABS   (GAMES_CON_COUNT + 7)
#define WALL_TAB_ALONE 1000   /* the tab number of Recents: a page of its own from Home, on no shelf, chip row or rail */
#define WALL_MAX    GAMES_MAX_TOTAL

#define WALL_TAB_ALL (-1)   /* no such tab: out of range */
#define WALL_TAB_FAV (-2)
#define WALL_TAB_REC (-3)   /* recently played, newest first (recent activity) */
#define WALL_TAB_TIME (-4)  /* play time (games_dash.h): no wall, it draws itself */
#define WALL_TAB_SAVES (-5) /* emulation settings: opens its own screen (saves_app.h) */
#define WALL_TAB_COVERS (-6) /* covers: opens its own screen (covers_app.h) */
#define WALL_TAB_PICK (-7)  /* what to play (games_suggest.h): no wall, it draws itself */
#define WALL_TAB_REFRESH (-8)   /* refresh: works on the shelf itself (games_refresh.h) */
#define WALL_TAB_IS_APP(con) ((con) <= WALL_TAB_TIME)   /* has no games of its own */

typedef struct { short con; short idx; } wall_ref_t;

/* Recomputes the tab list from the library (call after every rescan). */
void        games_wall_rebuild_tabs(void);
int         games_wall_tab_count(void);
/* WALL_TAB_REC, _FAV, _TIME, _SAVES, _COVERS, _PICK or the system index shown by `tab`. */
int         games_wall_tab_con(int tab);
/* A tab value's full name ("Recents", "Favorites", "Game Boy Advance", "Ports"). */
const char *games_wall_label(int tab_con);
/* The same when it must be narrower ("GB Advance"); the full name when it has no short form. */
const char *games_wall_label_short(int tab_con);
/* Short tab name for chips and console breadcrumbs ("favs", "GBA"). */
const char *games_wall_tab_short(int tab);
/* Collects the ROM refs of `tab`. Returns the count. */
int         games_wall_collect(int tab, wall_ref_t *out, int cap);
const game_rom_t *games_wall_rom(const wall_ref_t *ref);
/* Games a tab counts: without the PortMaster app itself. */
int         games_wall_game_count(int tab_con);
/* Cached "core installed" flag from the last games_wall_rebuild_tabs(). */
int         games_wall_core_ok(int con);
/* 1 when there is no game at all, only the PortMaster tab. */
int         games_wall_no_games(void);
/* The three empty faces: recents, favorites, any other tab. */
void        games_wall_empty(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab_con, int x, int y, int w, int h);
/* "no games yet" and how to add some, from (x, cy of the title). */
void        games_wall_no_games_text(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int cy);
/* Covers per row of a cover wall in the current interface. */
int         games_wall_cols(int tab);
/* One frame of a wall. rest = the focus stands still (files may be read). */
void        games_wall_render(app_ctx_t *ctx, SDL_Renderer *r, int tab, const wall_ref_t *refs, int n, int sel, int rest);
/* Drops cached textures (before the renderer goes away). */
void        games_wall_shutdown(void);
