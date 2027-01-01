/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/dkit.h"

#include <SDL.h>
#include "core/font.h"
#include "core/screen.h"
#include "core/theme.h"

/* Systems: everything PocketOS plays, the emulator that does it and the folder
 * its games go in; the third tab of Emulation settings (saves_app.c). */

void games_sys_all_open(void);                       /* looks once whether each emulator is there */
void games_sys_all_on_action(input_action_t act);
int  games_sys_all_at(int *n);                       /* which row of how many */
void games_sys_all_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th);
void games_sys_all_dots(const dk_t *k);   /* the new look */
