/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Console ui games catalog look (docs/ux/02-content-and-utility-apps.md §1.1b,
 * docs/ux/console-ui.md "games catalog"): every system has a colour family,
 * a flat pattern and a usual box shape. Everything patterned, tilted or
 * stickered is baked once into a small texture (per size, colours, tilt) and
 * only copied per frame: the A133P renders in software.
 *
 *   games_look.c       system table, patterned mats, cover art
 *   games_look_bake.c  stickers and tilted (rotated once) pieces */
#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"
#include "domains/games/games_library.h"

enum { GPAT_DOTS = 0, GPAT_STRIPES, GPAT_CHECKS, GPAT_COUNT };

/* Family (FAM_* of core/fun.h) and pattern of a system index or wall tab value
 * (WALL_TAB_ALL: grey dots, WALL_TAB_FAV: red dots). */
int glook_fam(int con);
SDL_Color glook_plain(const theme_t *th);   /* the plain card of Ports: surface over the background, opaque */
int glook_pat(int con);
/* Usual box shape of a system as width * 100 / height (140 wide box,
 * 70 tall box, 100 square, 57 slim case); 100 for unknown systems. */
int glook_ratio(int con);
/* The family's ink: the dot of the current system chip. */
SDL_Color glook_ink(const theme_t *th, int fam);
/* Pattern ink: the theme's text at ink_pct percent. */
SDL_Color glook_pat_ink(const theme_t *th, int ink_pct);

/* Rounded rect filled with `fill` and the pattern in `ink` (alpha used),
 * corners in `outside` (alpha 0: transparent corners); baked once per (size,
 * radius, colours, pattern). */
void glook_mat(SDL_Renderer *r, int x, int y, int w, int h, int rad, SDL_Color fill, int pat, SDL_Color ink,
               SDL_Color outside);

/* Coverage 0..1 of a rounded rect (0, 0, w, h, rad) at pixel (x, y): cuts alpha corners. */
float glook_cov(int x, int y, int w, int h, int rad);

/* Art of `rom` fitted whole inside (x, y, w, h); 0 when there is none (yet). */
int  glook_art(SDL_Renderer *r, int x, int y, int w, int h, const game_rom_t *rom);

/* Art of `rom` cropped to fill (x, y, w, h) edge to edge (no mat padding or
 * letterbox); 0 when there is none (yet). */
int  glook_art_fill(SDL_Renderer *r, int x, int y, int w, int h, const game_rom_t *rom);

/* Sticker: a pill (d == 0: 16 px bold text, 10 px padding) or a disc of
 * diameter d with the text centred, tilted deg degrees, baked once. Drawn with
 * its unrotated box's top-right corner at (rx, y). Returns the box width. */
int  glook_sticker(SDL_Renderer *r, font_ctx_t *f, int rx, int y, const char *text, int px, SDL_Color bg,
                   SDL_Color fg, int d, int deg);
/* Tilted piece: draw(r, ud) paints a w x h picture at (0, 0) on a target
 * cleared to `edge` at alpha 0 (the colour of its outline, so the rotated,
 * filtered edge does not darken); it is rotated deg once and cached by
 * (id, w, h, deg); the result is blitted centred on (cx, cy). Falls back to an
 * untilted live draw. */
typedef void (*glook_draw_fn)(SDL_Renderer *r, void *ud);
void glook_tilted(SDL_Renderer *r, Uint32 id, int w, int h, float deg, int cx, int cy, SDL_Color edge,
                  glook_draw_fn draw, void *ud);
/* FNV-1a over a string (cache keys). */
Uint32 glook_hash(const char *s, Uint32 seed);

void glook_mats_free(void);   /* games_look.c part of glook_shutdown */
/* Frees every baked texture (renderer going away, theme change is a miss). */
void glook_shutdown(void);
