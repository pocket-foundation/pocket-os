/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The game with its handheld look and bezel on the normal drawing path (desktop,
 * pause drawer): painted once at screen size by the fast path's painter, then
 * averaged down to the box asked for, so a small preview keeps the brightness
 * and does not shimmer. Repainted only when the frame or the look changed. */
#include <SDL.h>

int  ra_view_wanted(void);   /* the look needs this path (else retroarch.c scales the frame itself) */
int  ra_view_render(SDL_Renderer *r, SDL_Rect box, int dirty);   /* 0 = could not */
void ra_view_free(void);
