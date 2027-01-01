/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* A page that grows out of the tile it was opened from, and back into it (new Console UI, core/moves.h). The screen that
 * owns the tiles asks for it while it handles the press; the shell draws it (shell/shell_page.c): two pictures, the page
 * before and the page after, and only the window between them is drawn. They are held while it runs, 190 ms, not longer. */
#include <SDL.h>

void page_move(SDL_Rect tile, int close);   /* close: the page shown now goes into that tile */
int  page_move_asked(void);                 /* not begun: the next frame is its first */
int  page_move_on(void);
void page_move_begin(SDL_Renderer *r, int bot);   /* the page after it is drawn now, down to bot (the hint bar) */
/* One frame; `out` (up to 4) = what it touched. whole: everything is to be drawn. Returns how many, 0 = it is over. */
int  page_move_draw(SDL_Renderer *r, SDL_Color ground, int whole, SDL_Rect *out);
void page_move_stop(void);                  /* any time, also before the renderer goes */
