/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Modern ui games screen: systems rail (games_rail.h) on the left, a header,
 * the games and an info strip on the right (docs/ux/02 §1.1a). */
#include "core/screen.h"
#include "domains/games/games_browse.h"
#include "domains/games/games_wall.h"

#define GM_X   (games_browse_alone() ? 32 : 284)   /* games area: beside the rail, or the whole width */
#define GM_W   (1000 - GM_X)
#define GM_TOP 132
#define GM_BOT 488

int  games_wall_mod_cols(int tab);
void games_wall_mod_render(app_ctx_t *ctx, SDL_Renderer *r, int tab, const wall_ref_t *refs, int n, int sel, int rest);
