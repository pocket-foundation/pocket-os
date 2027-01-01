/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Home in the new look (ui_dots()): home_dots.c (tiles, cursor, buttons), home_dots_draw.c (drawing). */
#include "domains/home/home_priv.h"
#include "domains/home/home_recent.h"

#define HD_GAMES 7   /* the games L1 and R1 go through */

void        home_dots_enter(void);
void        home_dots_first(void);
void        home_dots_sync(void);   /* the list follows the history */
int         home_dots_action(app_ctx_t *ctx, input_action_t act);   /* 1 = used */
const char *home_dots_hint(void);
void        home_dots_render(app_ctx_t *ctx, SDL_Renderer *r);
int         home_dots_damage(SDL_Rect *out);
void        home_dots_opened(app_ctx_t *ctx, int key);   /* A on a tile: what it opened grows out of it */
void        home_dots_back(domain_id_t from);            /* ... and goes back into it */

SDL_Rect             hd_tile(int key);            /* HOME_KEY_*; RECENTS is the big one, the last game */
int                  hd_games(void);
int                  hd_game_at(void);
const recent_item_t *hd_game(void);               /* the one shown, NULL = nothing played yet */
const recent_item_t *hd_game_n(int i);
int                  hd_song(void);               /* a song or a video is loaded */
long long            hd_card(long long *left);    /* bytes of the card, 0 = not known */
