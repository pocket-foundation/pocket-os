/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* A console with two screens (Nintendo DS) on one panel: which of the two is large, and the pen. Logic only, no SDL and
 * no clock: scripts/test-duo.sh. What is seen of it: retroarch_duo_art.c and retroarch_paint.c.
 *
 * The two screens are one tall picture that slides under the panel. F2 slides to the other screen; held, it is a short
 * look, and letting go comes back. The right stick's position is the pen's place on the lower screen, at rest the
 * middle; L2, R2 or a press on the stick (R3) puts it down. While F2 is the turbo key or has a shortcut, L2 slides instead. Or, a choice in Settings, it is a pointer: the stick pushes it and it stays. docs/ux/02-content-and-utility-apps.md "Nintendo DS". */
#include <stdint.h>

/* The place on the 1024 x 768 panel: a DS pixel is 3.5 of ours, two of them always seven. */
enum { DUO_X = 128, DUO_W = 896, DUO_H = 672, DUO_GAP = 12, DUO_WAY = 588, DUO_FW = 1024, DUO_FH = 768 };
#define DUO_PEEK 0.45f   /* how bright the screen that only peeks in is */

enum { DUO_SAY_NONE = 0, DUO_SAY_SWITCH, DUO_SAY_PEN, DUO_SAY_BACK, DUO_SAY_BELOW };

typedef struct {
    float cam;             /* 0 = the upper screen, 1 = the lower one, between: on its way */
    float px, py;          /* the pen, in DS pixels of the lower screen */
    int   pen, down;       /* it is seen; it touches */
    int   key;             /* the key that slides is held */
    int   f2;              /* that key is F2, else L2 */
    int   say;             /* DUO_SAY_*: what stands in the strip */
} duo_look_t;

void ra_duo_begin(int on);           /* a game starts */
void ra_duo_end(void);
int  ra_duo_on(void);
void ra_duo_f2_set(int on);          /* F2 is free: it slides, and L2 touches */
int  ra_duo_f2(void);
void ra_duo_pointer_set(int on);     /* 0 = the stick is the place (default), 1 = it pushes the pen */
void ra_duo_stopped(void);           /* the game stands still: nothing is held any more, no slide half done */
/* One poll of the game, L2 = slide, R2 or R3 = touch (retroarch_input.c puts F2 and L2 there): takes L2, R2 and R3 out of its buttons. x, y: the right stick, -32767..32767, +y down. */
void ra_duo_pad(int16_t *pad, int x, int y);
/* The pen for the core (RETRO_DEVICE_POINTER over both screens, one below the other). */
int16_t ra_duo_pointer(unsigned id);
void ra_duo_step(double dt);         /* seconds since the last turn */
int  ra_duo_busy(void);              /* something of ours moves: every vblank wants a picture, also of a 30 fps game */
void ra_duo_look(duo_look_t *out);
/* How often the slide and the pen were used, 0..3 each: after three times the strip says nothing about it. l2 + 4 * pen. */
int  ra_duo_seen(void);
void ra_duo_seen_set(int seen);
