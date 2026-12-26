/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Volume / brightness OSD, toasts and the fast-forward mark over the game fast path. On the
 * handheld they are on a display layer of their own (fbdev_hud.h), drawn once per change: the
 * game's pages stay as they are. Without that layer they are drawn into the top rows of the UI
 * surface every frame and copied onto each page, which costs a heavy game a third of its frames. */
#include <SDL.h>
#include "core/screen.h"

/* Before the game frame. 0 = nothing for the pages: no HUD, or it is on its layer. 1 = no layer: the
 * band is in surf and the fast path lays it over each row as it writes it (no flicker).
 * Call every frame: want = 0 takes the layer away and clears the band the fast path holds. */
int  main_hud_prepare(app_ctx_t *shell, SDL_Renderer *r, SDL_Surface *surf, int fw, int fh, int want);
/* After the game frame: copy the band once more (rows the game did not rewrite). */
void main_hud_copy(SDL_Surface *surf, void *mem, int stride, int fw, int fh);
