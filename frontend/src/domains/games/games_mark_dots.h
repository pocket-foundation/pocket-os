/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The plates over a running game in the new look: turbo (games_turbo.c) and fast forward (games_ff.c). Always the dark
 * palette, whatever the theme: they lie on a game, not on a page. */
#include <SDL.h>
#include <stdint.h>

#define GMK_X 16      /* from the screen's edges */
#define GMK_Y 14
#define GMK_H 48
#define GMK_P 3       /* pixels from dot to dot */
#define GMK_DARK   ((SDL_Color){0x18, 0x19, 0x1B, 255})
#define GMK_INK    ((SDL_Color){0xF3, 0xEC, 0xDD, 255})
#define GMK_MUTED  ((SDL_Color){0xA9, 0xA4, 0x97, 255})
#define GMK_CREAM  ((SDL_Color){0xF0, 0xE9, 0xDA, 255})
#define GMK_ON     ((SDL_Color){0x17, 0x18, 0x1A, 255})
#define GMK_LIVE   ((SDL_Color){0xFF, 0x5A, 0x1F, 255})

typedef struct { uint32_t *px; int w, fresh; unsigned key; SDL_Texture *t; SDL_Renderer *r; } gmark_t;   /* key: the caller's, what it says */

void gmk_begin(gmark_t *m, int w, SDL_Color fill);
/* m NULL = only measures. Both return the x behind what was put. '*' is the sign for "times". */
int  gmk_word(gmark_t *m, const char *s, int x, SDL_Color c);
int  gmk_rows(gmark_t *m, const unsigned char *g, int cols, int rows, int x, SDL_Color c);
void gmk_copy(const gmark_t *m, void *mem, int stride, int x);
void gmk_show(gmark_t *m, SDL_Renderer *r, int x);
