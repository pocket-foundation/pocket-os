/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Left analog stick, for screens that move something smoothly (the photo
 * viewer pans with it). main_input.c stores the raw axes; a screen reads them
 * once per frame with stick_left(). Reading marks the stick as wanted, and
 * main.c keeps the frame rate up only while it is wanted AND deflected past
 * the dead zone, so a centred (or unused) stick costs zero idle redraws. */

/* Raw axis value, -32767..32767 (axis 0 = x, 1 = y; +y is down). */
void stick_set_left(int axis, int value);
/* Deflection past the dead zone, rescaled to -1..1 per axis. Returns 1 when
 * the stick is out of the dead zone, else 0 with *x = *y = 0. */
int  stick_left(float *x, float *y);
/* Deflected and read by a screen in the last few frames: keep frames coming. */
int  stick_busy(void);
