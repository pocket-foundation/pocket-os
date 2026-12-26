/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* A picture box of the games screens: the cover shown whole on the system's
 * mat, the game's name when it has no art, or the system's badge. Baked once
 * per box (alpha corners, so any wallpaper shows around it), then copied.
 * Console: the mat is the system's colour family with its pattern; modern: a
 * plain track fill, and `surface` under a name. */
#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"
#include "domains/games/games_library.h"

typedef struct {
    int w, h, rad;
    int pad;           /* mat kept free around art that does not fill the box */
    int flat_bottom;   /* only the top corners are round */
    int name_px;       /* > 0: a game without art shows its name; 0: the system's pixel badge */
} gcell_t;

void games_cell_draw(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const gcell_t *c, const game_rom_t *rom);
/* The mat alone (what a box shows until its picture is read). */
void games_cell_mat(SDL_Renderer *r, const theme_t *th, int x, int y, const gcell_t *c, int con);
/* The mat with the system's badge: a game that is gone from the card. */
void games_cell_sys(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const gcell_t *c, int con);
/* 1 when the box names the game itself: no art, and none on its way. */
int  games_cell_named(SDL_Renderer *r, const game_rom_t *rom);
/* The focused game on a wall, q already grown over the gaps: the cover alone with a
 * short bar under it, no title and never a frame; a game without art is its name on
 * the focus plate. */
void games_cell_focus(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, SDL_Rect q, int rad, int px, const game_rom_t *rom);
/* The marks that ride on a box: heart disc (d px), yellow continue disc, green finished disc. */
void games_mark_heart(SDL_Renderer *r, const theme_t *th, int x, int y, int d);
void games_mark_play(SDL_Renderer *r, const theme_t *th, int x, int y, int d);
void games_mark_done(SDL_Renderer *r, const theme_t *th, int x, int y, int d);
void games_cell_flush(void);
