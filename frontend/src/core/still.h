/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* A picture of the frame that is on the screen, bars and all, for an effect that starts from it
 * whatever screen that was. Taken just before the next frame wipes it. */
#include <SDL.h>

void         still_want(void);              /* any time: keep the frame shown now */
void         still_frame(SDL_Renderer *r);  /* the shell, before it draws a frame */
void         still_now(SDL_Renderer *r);    /* inside a frame: keep what is drawn of it so far */
SDL_Texture *still_tex(SDL_Renderer *r);    /* NULL = none (a window does not keep its pixels) */
int          still_draw(SDL_Renderer *r, Uint8 a);   /* over the whole screen; 0 = there is none */
SDL_Texture *still_take(SDL_Renderer *r, SDL_Rect q);   /* a part of what is drawn now, as a texture of the caller's; NULL = none */
void         still_free(void);              /* also before the renderer goes */
