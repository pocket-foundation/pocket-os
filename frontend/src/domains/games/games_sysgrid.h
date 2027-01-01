/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/screen.h"

/* Console ui only (docs/ux/02-content-and-utility-apps.md §1.1b, docs/ux/console-ui.md):
 * the games app opens on the systems shelf: one cartridge per wall tab (recents, favs, one per
 * system with games, ports), four across. The focused cartridge IS the wall
 * tab: A opens that system's wall, B on the wall comes back here. X resumes
 * the last game from anywhere on the shelf, or opens PortMaster while the
 * ports cartridge has focus. Modern ui never shows this level (its systems are
 * the rail, games_rail.h). */

/* 1 while the shelf is the visible level (always 0 in modern ui). */
int  games_sysgrid_shown(void);
/* Switch between the shelf (1) and the wall (0). */
void games_sysgrid_show(int on);

enum { SG_NONE = 0, SG_OPEN, SG_LEAVE, SG_MOVED, SG_X };
/* D-pad moves *tab across the cartridges; A = SG_OPEN, B = SG_LEAVE, X = SG_X. */
int  games_sysgrid_on_action(input_action_t act, int *tab);
/* 1 when X on this tab opens PortMaster (the Ports tile). */
int  games_sysgrid_x_ports(int tab);
/* Hint bar copy of the shelf. */
const char *games_sysgrid_hint(int tab);
void games_sysgrid_render(app_ctx_t *ctx, SDL_Renderer *r, int tab);
/* The game X starts, for the right end of the hint bar; NULL = none. */
const char *games_sysgrid_last(const app_ctx_t *ctx, int tab);
