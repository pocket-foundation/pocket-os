/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Play Time, the games dashboard (docs/ux/games-dashboard.md): how long was
 * played in the last days, the games by most played, last played and
 * finished, and what was unlocked last (RetroAchievements). A tab of the games screens (WALL_TAB_TIME) that games_browse.c
 * routes to; the numbers come from games_stats.h and are worked out when it
 * opens or one changes, never on a timer.
 * Files: games_dash.c (lists, buttons), games_dash_draw.c, games_dash_sheet.c (Y),
 * games_dash_achv.c (the fourth list). */
#include "core/screen.h"
#include "domains/games/games_stats.h"

void games_dash_reset(void);    /* Games is opened: first list, first row */
void games_dash_stale(void);    /* opened, or the library was read again: work the numbers out again */
int  games_dash_any(void);      /* there is something to show, so to enter */

enum { DASH_STAY = 0, DASH_BACK, DASH_RAIL };   /* RAIL: modern, Left */
int  games_dash_action(app_ctx_t *ctx, input_action_t act);
void games_dash_render(app_ctx_t *ctx, SDL_Renderer *r);
int  games_dash_modal(void);    /* its options are open */
void games_dash_sheet_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *games_dash_hint(void);
const char *games_dash_meta(void);   /* "2 / 12", NULL = nothing to count */

/* "last 7 days", "last 3 days", "today"; NULL = no days to speak of. */
const char *games_span_label(const game_sums_t *s);
/* The system index of a record whose game may be gone; -1 = not known any more. */
int  games_stat_con(const game_stat_t *g);
/* Sets or takes back the finished mark and says so. 0 = saved. */
int  games_done_toggle(app_ctx_t *ctx, const char *folder, const char *rel);
