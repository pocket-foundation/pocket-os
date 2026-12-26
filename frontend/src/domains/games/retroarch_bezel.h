/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The printed frame around a handheld's screen while a game plays: a 1024 x 768 PNG
 * with a see-through opening, shipped as assets/bezels/<system folder>.png (credits
 * in CREDITS.md there); <SD1>/.pocketos/bezels/<folder>.png replaces or adds one.
 * The game is drawn in the opening and the frame's soft shadow over its edges. */
#include <SDL.h>
#include <stdint.h>

void     ra_bezel_system(const char *folder);   /* game start: whose bezel ("" = none) */
int      ra_bezel_has(void);                    /* this system has one */
/* Opening for a w x h screen when the bezel shows (setting on, shape not "fill the screen"); decodes on first use. */
int      ra_bezel_open(int w, int h, SDL_Rect *opening);
/* The frame itself over black, one opaque screen row (the panel honours the top byte: 0 there shows black). */
void     ra_bezel_row(uint32_t *to, int y, int n);
/* The shadow over n picture pixels that start at screen (x, y). */
void     ra_bezel_shade(uint32_t *px, int x, int y, int n);
void     ra_bezel_free(void);
