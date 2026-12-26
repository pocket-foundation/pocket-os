/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* A GPU core's picture straight onto the screen: the GPU scales it into the hidden
 * framebuffer page (a dma-buf of /dev/fb0), so no pixel goes through the CPU. For the
 * sharp and soft looks without a bezel; everything else is read back (ra_hw_read). */
#include <SDL.h>
#include <stddef.h>

/* The GPU can draw the next frames (asks the driver once a game). */
int  ra_show_can(void);
/* Where they go: the page's offset in the framebuffer, -1 = read back as usual. */
void ra_show_target(long off);
int  ra_show_on(void);
/* Queue the kept picture (ra_hw_keep) into rows d.y .. d.y + d.h of the page, black beside it. 0 = ok. */
int  ra_show_draw(int stride, int fw, SDL_Rect d, int soft);
/* Cheaper still: the core itself draws its next picture (w x h) into the framebuffer at `off`; rows below
 * it, up to the largest height the core has, may turn black.
 * Call it after ra_show_target(), before the core runs. 1 = it will; then ra_show_drawn() takes the place of
 * ra_show_draw(): 0 = the picture is there. For a picture that came another way ra_show_draw() refuses (-1). */
int  ra_show_into(long off, int w, int h, int stride);
int  ra_show_drawn(void);
/* What the pan has to wait for: takes the fence of the last draw (NULL = none).
 * Any thread may wait; waiting also frees it. */
void *ra_show_fence(void);
void ra_show_wait(void *fence);
void ra_show_forget(void);   /* the core's picture has another size: before that */
void ra_show_end(void);   /* before the context goes */
