/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Boot scene: rest plate (from bootlogo.bmp), text coverage masks, a float
 * rounded-box rasteriser and dirty-region redraw (docs/ux/boot-animation.md §1, §6). */
#include <stdint.h>
#include "anim.h"

typedef struct {
    uint8_t *mem;            /* first visible pixel */
    int      stride;         /* bytes per row */
    int      w, h;
    int      ro, go, bo, to; /* channel bit offsets; to < 0: no alpha channel */
} canvas_t;

/* Loads the BMP, keeps the plate crop + masks. With a canvas: if the screen does
 * not already show the plate (U-Boot splash gone), blits the whole plate once. */
int  scene_init(const char *bmp_path, canvas_t *c);
/* Redraws the regions whose inputs changed since the previous call. Regions at
 * their rest values are blitted from the plate. Returns the pixels written. */
int  scene_update(canvas_t *c, const boot_state_t *s);
/* The end frame E1: bg canvas + the mark at rest (plate pixels). */
int  scene_finish(canvas_t *c);
void scene_free(void);
