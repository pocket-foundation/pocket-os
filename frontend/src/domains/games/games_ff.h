/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <stddef.h>
/* Fast forward: its speed, whether it was left on, and the "» 3x" mark in the game.
 *
 * One speed (2x, 3x or 4x; 3x unless changed; settings.conf game_ff_speed) for both
 * ways to use it: holding modifier + right (games_hotkeys.c), or A on the pause
 * menu's "fast forward" row, which leaves it on until it is switched off there, by
 * modifier + right, or by quitting the game. It never runs while the game is paused
 * or rewinding; saving, loading and resetting leave it alone, and so does music
 * (only the game's own sound is off meanwhile). */
#include <SDL.h>
#include "core/screen.h"

#define FF_MIN 2
#define FF_MAX 4   /* retroarch_plan.c runs as many frames as fit the time, up to this many times normal speed */

int  games_ff_speed(void);            /* 2..4, the chosen speed */
void games_ff_step(int dir);          /* one step slower / faster (no wrap), remembered */
int  games_ff_on(void);               /* left on from the pause menu */
void games_ff_value(char *out, size_t cap);   /* "4x", "On · 4x", "Up to 4x, now 2.5x" */
void games_ff_set_on(app_ctx_t *ctx, int on);   /* with its toast; ctx NULL = quietly */
/* Once a frame before retroarch_tick: hold = the shortcut is down, run = the game moves forward now. */
void games_ff_frame(int hold, int run);

/* The mark, top right: "»" and the speed. The chosen one, or the speed really
 * reached when the game is too heavy for it (measured over a second, half steps). */
void games_ff_mark(app_ctx_t *ctx, SDL_Renderer *r);
void games_ff_mark_direct(void *mem, int stride, int w, int h);   /* same, /dev/fb0 fast path */
int  games_ff_mark_w(void);           /* its width now, 0 = no mark */
int  games_ff_mark_shown(void);
int  games_ff_mark_value(void);       /* what it says, tenths; 0 = no mark */
void games_ff_mark_layer(int on);     /* it is on a layer over the pages (main_hud.c): the fast path has none to draw */
int  games_ff_mark_changed(void);     /* it came, went or reads differently since the last call: redraw the page whole */
