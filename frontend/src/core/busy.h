/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Three dots that keep moving while the UI thread is held up (a game is being loaded). A small
 * thread writes only them, into the page that is on the screen; nothing else may draw meanwhile. */
#include <SDL.h>
#include <stdint.h>

#define BUSY_W 112   /* a dark pill under them, so they show on a picture too */
#define BUSY_H 40

/* The page on the screen (ARGB rows of *pitch pixels), NULL = the dots cannot be shown. */
void  busy_set_page(uint32_t *(*page)(int *pitch));
/* How strong dot i (0..2) is, `ms` after the dots came: 0..1. The caller's own drawing uses the same. */
float busy_dot(int i, Uint32 ms);
void  busy_draw(SDL_Renderer *r, int cx, int cy, Uint32 ms, SDL_Color bg, SDL_Color ink);   /* by the UI thread */
/* From now until busy_end(): the dots around (cx, cy), as if they came at tick t0 (may be later). */
void  busy_begin(int cx, int cy, Uint32 t0, SDL_Color bg, SDL_Color ink);
void  busy_end(void);
