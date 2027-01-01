/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The timeline, curves and colours of the start screen (docs/ux/boot-animation.md, mock docs/boot-dots-mock.html).
 * Times in ms since the first animated frame, colours 0xRRGGBB (the dark palette of core/theme_con.c). */
#include <stdint.h>

#define C_BLACK  0x000000u
#define C_FIELD  0x46484Cu   /* a dot of the field on the crest of a wave */
#define C_OFF    0x2C2E31u   /* a dot of the name that is not lit yet */
#define C_INK    0xF3ECDDu
#define C_LIVE   0xFF5A1Fu   /* "OS" */

#define T_BELL   2200.0      /* the bell in boot.wav: the last letter is lit, a wave starts */
#define T_LOOP   2600.0      /* the earliest exit; waves repeat from here */
#define X1_MS    600.0       /* the exit: the field fades, the name shrinks away from the left */

double   ease(double v);             /* 0..1, slow at both ends */
double   spring(double ms);          /* 0 -> 1 with a small overshoot, 0 before its time */
double   seg(double t, double a, double b);   /* where t is between a and b, 0..1 */
uint32_t mix_rgb(uint32_t a, uint32_t b, double p);
/* When the exit starts after a ready request at time t. */
double   boot_exit_start(double t);
