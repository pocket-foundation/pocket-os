/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What Home's tiles say about the apps, handed over by the apps themselves (Home never includes one):
 * how much there is in each, the state of the radio, and the picture of a game. */
#include "core/recents.h"

enum { HOME_GAMES = 0, HOME_SYSTEMS, HOME_VIDEOS, HOME_BOOKS, HOME_SAVED,   /* counted when the app looked; kept in <prefs dir>/home-counts */
       HOME_WIFI = HOME_SAVED, HOME_FACTS };                               /* live: settings_net_bar_level() */
void home_fact_set(int what, int n);
int  home_fact(int what);   /* -1 = not known yet */

typedef struct { struct SDL_Texture *pic; char tag[12], when[48]; } home_game_t;   /* pic: w x h, NULL = none, or on its way */
typedef void (*home_game_fn)(struct SDL_Renderer *r, const recent_item_t *it, int w, int h, home_game_t *out);
void home_game_register(home_game_fn fn);
void home_game(struct SDL_Renderer *r, const recent_item_t *it, int w, int h, home_game_t *out);
