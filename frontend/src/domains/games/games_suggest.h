/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* "What to play": a hand of paper cards, one game on each, that says why it is there (docs/games-suggest-mock.html, "hand
 * of cards", user decision 2026-12-31). A tab of the games screens (WALL_TAB_PICK) that games_browse.c routes to. Nothing
 * starts before A. Right or X: the next card, Left: the one before, Select: shuffle, L1 / R1: one system or all.
 * Files: games_suggest.c (the cards in hand, buttons), games_suggest_move.c (where each card lies, how it gets there and
 * the shuffle), games_suggest_card.c (what is on a card), games_pick.c (which games and why), core/tilt.c (drawing). */
#include "core/screen.h"
#include "domains/games/games_pick.h"

enum { SUGGEST_STAY = 0, SUGGEST_BACK };
void games_suggest_open(int con);          /* a new hand: -1 = all systems */
void games_suggest_close(void);            /* Games is opened anew, or the page was left */
int  games_suggest_action(app_ctx_t *ctx, input_action_t act);
void games_suggest_render(app_ctx_t *ctx, SDL_Renderer *r);
const wall_ref_t *games_suggest_ref(void); /* the game on the top card, NULL = none */
const char *games_suggest_hint(void);
const char *games_suggest_crumb(void);
void games_suggest_tick(app_ctx_t *ctx, int shown);   /* main loop: starts the game once its card came forward; gives the pictures back */
void games_suggest_shutdown(void);         /* before the renderer goes */
