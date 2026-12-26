/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Pause drawer › core options (GMENU_CORE_OPTS, routed by games_menu_sub.c):
 * change an option, put one back to its default (X), or all of them (Y, asks once more). */
#include <SDL.h>
#include "core/screen.h"

void        games_core_opts_open(void);
int         games_core_opts_on_action(app_ctx_t *ctx, input_action_t act);   /* 1 = back to the drawer */
void        games_core_opts_render(app_ctx_t *ctx, SDL_Renderer *r, char *help, size_t hcap);
const char *games_core_opts_hint(void);
