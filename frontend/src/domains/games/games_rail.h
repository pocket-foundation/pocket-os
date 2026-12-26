/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Modern ui: the systems down the left of the games screen. */
#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"

/* focused = the d-pad is in the rail, else `tab` is only marked as current. */
void games_rail_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab, int focused);
