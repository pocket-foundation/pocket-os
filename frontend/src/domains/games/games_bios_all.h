/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/dkit.h"

#include <SDL.h>
#include "core/font.h"
#include "core/screen.h"
#include "core/theme.h"

/* BIOS files: the list of every system that uses them and its status, games or
 * not; the second tab of Emulation settings (saves_app.c). */

void games_bios_all_open(int con);                    /* looks at the card; con = the system to focus, -1 = the first */
int  games_bios_all_on_action(input_action_t act);    /* the system A was pressed on, else -1 */
int  games_bios_all_con(void);                        /* the focused system, -1 = none */
int  games_bios_all_at(int *n);                       /* which row of how many */
void games_bios_all_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th);
void games_bios_all_dots(const dk_t *k);   /* the new look */
