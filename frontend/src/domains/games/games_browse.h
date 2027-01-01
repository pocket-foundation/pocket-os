/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Browsing the library: which tab, which game, and what every button does
 * there. Console: the systems shelf, then one system's wall. Modern: the rail
 * and its games on one screen. game_overlay_screen.c owns running games and
 * calls in here while none runs; starting one goes back through
 * game_overlay_launch(). */
#include "core/screen.h"
#include "domains/games/games_wall.h"

void        games_browse_enter(int from_outside, int from_home);   /* scan again; from_outside: console opens on the shelf; from_home: on its first tile, favorites */
void        games_browse_rescan(void);
void        games_browse_action(app_ctx_t *ctx, input_action_t act);
void        games_browse_render(app_ctx_t *ctx, SDL_Renderer *r, int sheet_open);   /* and its own sheets */
/* Focus a game (search, recent activity) or a tab with its cursor (back from a port). */
int         games_browse_focus(const char *path, wall_ref_t *ref);   /* 0 = not in the library */
void        games_browse_show(int tab_con, int sel);
void        games_browse_follow(const wall_ref_t *ref);   /* switched to that game: leaving it lands on it; Recents and Play Time stay */
void        games_browse_recents(void);             /* Home > Recents: that list alone; B leaves */
int         games_browse_alone(void);               /* it is on the screen */
int         games_browse_full(void);                /* and as the reel (games_reel.h): it draws the whole screen */
void        games_browse_cursor(int *tab_con, int *sel);
void        games_browse_played(void);              /* a game started: it is first in recents now */
int         games_browse_cards(void);               /* What to play is on the screen: Select shuffles there */
void        games_browse_back(domain_id_t from);     /* from a page opened from a tile of the shelf */
int         games_browse_damage(SDL_Rect *out);      /* screen.h, 0 = all of it */
int         games_browse_modal(void);               /* one of its sheets is open */
const char *games_browse_hint(const app_ctx_t *ctx);
const char *games_browse_meta(const app_ctx_t *ctx);
const char *games_browse_crumb(void);
