/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/screen.h"

typedef enum {
    GMENU_MAIN = 0,
    GMENU_DISPLAY,
    GMENU_CHEATS,
    GMENU_CORE_OPTS,
    GMENU_TURBO,   /* turbo buttons (games_turbo_page.c) */
    GMENU_ACHV,    /* achievements (achv_list.h), full screen, routed by games_pause.c */
    GMENU_STATES,  /* save-state slot grid (games_slots.c), routed by games_pause.c */
    GMENU_SWITCH,  /* "Switch game" (games_reel.h), routed by games_pause.c */
    GMENU_MUSIC,   /* quick music view in the drawer (media_quick_*), routed by games_pause.c */
} gmenu_view_t;

void        games_sub_reset(gmenu_view_t view);
/* Returns 1 to return to GMENU_MAIN, 0 to stay in sub-view */
int         games_sub_on_action(app_ctx_t *ctx, gmenu_view_t view, input_action_t act);
void        games_sub_render(app_ctx_t *ctx, SDL_Renderer *r, gmenu_view_t view,
                             const char *con_tag, SDL_Color brand,
                             char *help_out, size_t help_cap);
const char *games_sub_hint(gmenu_view_t view);
