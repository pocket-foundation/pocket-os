/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Draws the start screen: a field of small dots, one per cell of a grid, and "PocketOS" in the same grid. Only
 * cells that changed are written (docs/ux/boot-animation.md). */
#include <stdint.h>

typedef struct {
    uint8_t *mem;            /* first visible pixel */
    int      stride;         /* bytes per row */
    int      w, h;
    int      ro, go, bo, to; /* channel bit offsets; to < 0: no alpha channel */
} canvas_t;

/* Looks at what is on the screen: the first frame (bootlogo.bmp of this version, from U-Boot) stays as it is,
 * anything else is swept away by the first wave. keep: 0 draws the first frame instead. */
int  scene_init(canvas_t *c, int keep);
/* The screen at time t (ms); xs: when the exit started, or < 0. Returns the pixels written. */
int  scene_update(canvas_t *c, double t, double xs);
void scene_free(void);
