/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* A PNG shipped with the OS that a file on the card can replace: looked up as
 * <SD1>/.pocketos/<set>/<name>.png, then /usr/share/pocketos/<set>, then the
 * repo's assets (desktop). Transparent margins are trimmed, so every picture
 * fills its box alike. The caller keeps the pic_t; a missing file is
 * remembered in it, so the disk is looked at once. */
#include <SDL.h>

typedef struct { SDL_Texture *tex; SDL_Rect src; signed char state; } pic_t;   /* zeroed = not looked at yet */

/* Loads on first use, then draws it centred in box, aspect kept. 0 = there is no such picture. */
int  pic_draw(SDL_Renderer *r, pic_t *p, const char *set, const char *name, SDL_Rect box);
void pic_free(pic_t *p);
int  pic_exists(const char *set, const char *name);                                   /* some folder has it */
unsigned char *pic_pixels(const char *set, const char *name, int *w, int *h);   /* r g b a bytes, untrimmed; free() it */
