/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The achievements of one game, to read: unlocked first, the newest on top. From "About this game" and
 * the in-game menu; everything comes from the card (achv_data.h). */
#include "core/screen.h"

int         achv_list_open(const char *key, const char *title);   /* 0 = nothing known about that game */
void        achv_list_show(unsigned id);                          /* the cursor on that one */
void        achv_list_pictures(void);                              /* fetches the missing ones; no game runs */
void        achv_list_close(void);
int         achv_list_shown(void);
void        achv_list_action(input_action_t act);                 /* B closes it */
void        achv_list_render(app_ctx_t *ctx, SDL_Renderer *r, int bands);   /* bands: draws its own top and bottom bar */
const char *achv_list_hint(void);
