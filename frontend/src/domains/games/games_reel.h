/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The reel: the games played last as large pictures of where each was left, one in the middle and the next ones
 * peeking in from the sides (docs/recents-switch-mock.html). Two uses: Recents (games_browse.c has its cursor and
 * buttons) and "Switch game" in the in-game menu, which starts with the running game and has its own cursor here. */
#include "core/screen.h"
#include "domains/games/games_library.h"
#include "domains/games/games_wall.h"

/* One frame, the whole screen: refs[sel] in the middle; hint = the buttons. live: which of refs is the running game, -1 = none. */
void games_reel_draw(app_ctx_t *ctx, SDL_Renderer *r, const wall_ref_t *refs, int n, int sel, int live, const char *hint);
/* It opens now, on sel. SLIDE: the card comes in from the right (Recents). BACK: the screen of the running game steps
 * back and becomes the middle card. STILL: it just stands there. */
enum { REEL_SLIDE = 0, REEL_STEP_BACK, REEL_STILL };
void games_reel_enter(int sel, int how);
/* The middle card of the last frame. *pic: it is a picture of the game (else its cover, which stands at *at). */
SDL_Texture *games_reel_card(const game_rom_t *rom, SDL_Rect *at, int *pic);
/* The running game is left: `screen` (its whole screen, taken over) becomes its card until the saved picture is there. */
SDL_Texture *games_reel_left(SDL_Renderer *r, const game_rom_t *rom, SDL_Texture *screen);
int  games_reel_ready(void);          /* the last frame had its middle card and the ones beside it */
SDL_Rect games_reel_place(void);      /* where the middle card stands */
void games_reel_corners(SDL_Renderer *r, SDL_Rect card);   /* rounds a card drawn on the reel's ground */
void games_reel_tick(void);           /* main loop: lets go of the pictures a while after the last frame */
void games_reel_free(void);
void games_reel_shutdown(void);       /* before the renderer goes */
SDL_Color games_reel_ground(void);

/* The new look (games_reel_dots.c): the tile under the middle card and the hint bar; "Running" on the card. */
void games_reel_words(app_ctx_t *ctx, SDL_Renderer *r, const game_rom_t *rom, int now, int shown, int sel, int n, const char *hint);
void games_reel_running(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect card);

/* ---- Switch game ---- */
enum { REEL_STAY = 0, REEL_BACK, REEL_PICK };
int  games_reel_switch_any(void);     /* 1 when another game was played */
void games_reel_switch_fresh(void);   /* a game starts from outside the reel: the order is made anew, newest first */
void games_reel_switch_open(int from_play);   /* from_play: over the game itself, not over its menu */
int  games_reel_switch_action(input_action_t act);
void games_reel_switch_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *games_reel_switch_hint(void);
int  games_reel_switch_ref(wall_ref_t *out);   /* the pick; 0 = the running game itself */
/* The running game's spot cannot be saved: 1 = the user said yes to that already, 0 = it is asked now. */
int  games_reel_switch_sure(void);
