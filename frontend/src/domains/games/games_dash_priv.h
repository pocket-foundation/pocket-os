/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What the files of Play Time share (games_dash.h). */
#include "domains/games/games_dash.h"
#include "domains/games/games_dash_achv.h"

enum { DASH_ACHV = STATS_DONE + 1, DASH_LISTS };   /* the list after those of games_stats.h: v is NULL */

#define DASH_YEAR 371   /* 53 weeks */
typedef struct {
    game_stat_t *v;      /* the list shown; folder / rel are our own copies */
    int          n, list, sel;
    game_sums_t  sums;
    long long    day[STATS_WEEK];   /* oldest first, today last */
    long long    year[DASH_YEAR];   /* the same for a year (the new look) */
} dash_t;
const dash_t *games_dash_state(void);
int  games_dash_page(void);             /* whole rows in view */

/* games_dash_dots.c: the new look */
void games_dash_dots_render(app_ctx_t *ctx, SDL_Renderer *r, const dash_t *d);
int  games_dash_dots_page(void);

void games_dash_sheet_open(const game_stat_t *g);
int  games_dash_sheet_action(input_action_t act);
void games_dash_picked(app_ctx_t *ctx, int what);
enum { DS_NONE = 0, DS_DONE, DS_FAV, DS_CLOCK, DS_FORGET };
const char *games_dash_sheet_hint(void);
