/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* One brightness slider over two things (user decision 2026-12-27): from 50 % up it is the backlight, 50 % is the
 * lowest the panel can do, and below that a curve in the display darkens the picture itself, for the night. */
#define LIGHT_MIN 10

typedef struct { int raw, top, gamma; } light_t;   /* backlight 0..255; what white becomes in %; gamma x 100 (100, 100 = the picture as it is) */

light_t light_at(int pct, int part);   /* the slider at pct; part: percent of that light (the screen dims before it goes off) */
int     light_from_old(int pct);       /* the slider of up to 1.0.2 (all backlight, linear): the same light now */
int     light_to_old(int pct);         /* and back, for a system that was updated and is started again */
