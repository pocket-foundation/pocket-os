/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Tilted pictures on top of one another, drawn into plain ARGB pixels (the cards of "What to play"). SDL's software
 * renderer needs several ms for one rotated picture; here every pixel of the page is painted once, whatever lies under
 * it, smoothly sampled, by three threads. All pictures are opaque with round corners. */
#include <stdint.h>

typedef struct {
    const uint32_t *px;      /* w x h, ARGB, stays valid during the call */
    int   w, h, rad;
    float cx, cy;            /* where its centre goes */
    float deg;               /* clockwise */
    float scale, sx;         /* size; sx: 1 .. 0, narrower about its own upright axis (a card that turns over) */
    float shade;             /* 0 = as it is .. 1 = the ground's colour */
} tilt_t;

/* out: w x h pixels, filled with `ground`, then t[0] (the lowest) .. t[n - 1]. */
void tilt_draw(uint32_t *out, int w, int h, uint32_t ground, const tilt_t *t, int n);
void tilt_stop(void);        /* ends the two helper threads; the next draw starts them again */
