/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Handheld screen looks for the software game drawer: the dot matrix, rgb lcd and
 * fine lcd pictures. They are the shaders dot.glsl (Themaister, public domain),
 * lcd-grid-v2.glsl (cgwg) and lcd3x.glsl (Gigaherz, public domain) of
 * libretro/glsl-shaders worked out as weight tables (gentle lcd is our own: clean pixels, a faint
 * grey grid, no colour stripes; the game boys start with it, user feedback 2026-12-23): every screen pixel is up to
 * 3 x 3 game pixels times a weight per colour. Tables are built once per
 * geometry; drawing a row is a few 8-bit multiplies. */
#include "domains/games/retroarch_fx.h"

#define RA_LCD_MAX_W 2048

typedef struct { uint32_t px[3][RA_LCD_MAX_W]; int have[3]; } ra_lcd_lines_t;   /* a thread's stretched source rows */

int  ra_lcd_is(ra_shader_t s);
/* Tables for a w x h picture drawn dw x dh (cheap when nothing changed). 0 = cannot, draw it sharp. */
int  ra_lcd_setup(ra_shader_t s, unsigned w, unsigned h, int dw, int dh);
/* Once per new frame: is this a grey game boy picture, to be shown in the first game boy's green? */
void ra_lcd_frame(const uint32_t *src, unsigned w, unsigned h, int green);
void ra_lcd_begin(ra_lcd_lines_t *l);   /* before a thread's first row of a frame */
void ra_lcd_row(const uint32_t *src, unsigned w, unsigned h, int y, uint32_t *out, ra_lcd_lines_t *l);
void ra_lcd_reset(void);                /* a new game */
