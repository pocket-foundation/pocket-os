/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Turbo as the player sees it: the mark in the game, which says everything, the blinking light of the key, and the page in the in-game
 * menu (games_turbo_page.c). User decision 2026-12-30 (docs/turbo-mock.html): the button presses itself without being
 * held; which buttons repeat is never kept: reset, quit and another game end it. */
#include <SDL.h>
#include <stdint.h>
#include "core/screen.h"

int         games_turbo_key(void);                  /* 1 = F1, 2 = F2, 0 = off (Settings > Buttons > Shortcuts) */
const char *games_turbo_key_name(void);
const char *games_turbo_names(char *out, size_t cap);   /* "A and B" */
const char *games_turbo_btn(int lr);                /* LR_A -> "A" */
void        games_turbo_frame(app_ctx_t *ctx, int playing);   /* once per shown frame */
int         games_turbo_action(app_ctx_t *ctx, input_action_t act);   /* in the menu: the key ends turbo; 1 = it did */
void        games_turbo_end(void);                  /* reset, quit */

/* The mark, left of fast forward's (games_ff.h: the same two ways to draw). */
void games_turbo_mark(app_ctx_t *ctx, SDL_Renderer *r);
void games_turbo_mark_direct(void *mem, int stride, int w, int h);
int  games_turbo_mark_shown(void);
int  games_turbo_mark_changed(void);
unsigned games_turbo_mark_value(void);              /* what it says; 0 = no mark */
void games_turbo_mark_layer(int on);

/* The speed is the one thing of turbo that is kept, per game: <SD1>/.pocketos/turbo.tsv, "folder<TAB>path<TAB>0 slow |
 * 2 fast", no line = normal. After the game started. */
void        games_turbo_game(const char *folder, const char *rel);

/* The page in the in-game menu: the speed, and a switch for each button. */
void        games_turbo_page_open(void);
int         games_turbo_page_action(app_ctx_t *ctx, input_action_t act);   /* 1 = back */
void        games_turbo_page_render(app_ctx_t *ctx, SDL_Renderer *r, char *help, size_t cap);
const char *games_turbo_page_hint(void);
