/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Settings in the new look (ui_dots()): the same tiles, rows and choices, drawn with dots (settings_dots.c). */
#include "domains/settings/settings_priv.h"

/* The page's name in dots at the top left, "3 of 10" at the right (n = 0: nothing). */
void settings_dots_head(app_ctx_t *ctx, SDL_Renderer *r, const char *name, int at, int n);
/* A whole page (about, storage, wi-fi...): black, its name in dots, a note at the right. */
void settings_dots_page(app_ctx_t *ctx, SDL_Renderer *r, const char *name, const char *note);
/* Under a row of such a page: the chosen fill, else the thin dotted line below it. */
void settings_dots_plate(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int foc);
void settings_dots_grid(app_ctx_t *ctx, SDL_Renderer *r, int cat);
SDL_Rect settings_dots_tile(int cat);
int  settings_dots_damage(int cat, SDL_Rect *out);   /* while only the fill moves */
/* What a row has at its right edge rx; both return its left edge. */
/* id: whose it is, so that it moves when it changes (MV_M_* in core/moves.h); 0 = it jumps. */
int  settings_dots_level(app_ctx_t *ctx, SDL_Renderer *r, int id, int v, int max, const char *s, int rx, int cy, int foc);
int  settings_dots_switch(app_ctx_t *ctx, SDL_Renderer *r, int id, int on, int rx, int cy, int foc);
void settings_dots_arrow(SDL_Renderer *r, int tip, int cy, int dir, SDL_Color c);   /* 9 x 16 */
