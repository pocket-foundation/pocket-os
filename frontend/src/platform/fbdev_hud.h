/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* A small picture over the game's page, on a display engine layer of its own (/dev/disp). The engine
 * mixes it in while it scans the page out, so it costs the game nothing, and it stays sharp when the
 * page itself is a small one that is shown enlarged (fbdev_pan.h). */
#include <SDL.h>

/* fbdev_open: the mapped framebuffer, its rows and the address the display engine knows it by. Also
 * takes a layer away that a crashed UI left on. */
void fbhud_open(void *mem, int stride, int rows, unsigned long long addr);
int  fbhud_can(void);     /* 0 = no layer here: the HUD has to be drawn into each page */
/* Show part rc of an ARGB surface (colours multiplied by alpha, as SDL leaves them on a cleared one) at
 * the same place of the panel, from the next vblank on; 0 = it did not work, fbhud_can() is 0 now. */
int  fbhud_show(const SDL_Surface *surf, SDL_Rect rc);
void fbhud_hide(void);    /* cheap when nothing is shown */
void fbhud_close(void);
