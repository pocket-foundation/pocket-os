/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The pictures of achievements, from the card: a few are kept as textures, the grey one of a locked
 * achievement is made here from the same file. */
#include <SDL.h>

void achv_pic_begin(void);   /* a frame that may show many: a few are read per frame, the rest with the next ones */
/* Draws it into an s x s box, or a plain tile with a cup when it is not there. */
void achv_pic_draw(SDL_Renderer *r, const char *badge, int grey, int x, int y, int s, SDL_Color tile, SDL_Color ink);
/* Pictures that are not on the card are fetched when a list is opened with Wi-Fi: what was unlocked without
 * it has none yet. want() each of them, then get(). Not for the running game: achv.c does that. */
void achv_pic_want(const char *badge);
void achv_pic_get(void);
void achv_pic_free(void);
void achv_cup(SDL_Renderer *r, int px, int cx, int cy, SDL_Color c);   /* the sign for achievements */
