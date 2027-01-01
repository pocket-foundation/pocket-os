/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/dkit.h"
/* Emulation settings, tab "Achievements": gets the achievements of all games so they count without Wi-Fi
 * (docs/achievements-offline-mock.html). What it does is in achv_off.h. */
#include "core/screen.h"

void achv_tab_open(void);
void achv_tab_on_action(app_ctx_t *ctx, input_action_t act);   /* not B */
void achv_tab_render(app_ctx_t *ctx, SDL_Renderer *r);
void achv_tab_sheet_render(app_ctx_t *ctx, SDL_Renderer *r);
int  achv_tab_sheet(void);                                     /* 1 = its options are open: they take every button */
const char *achv_tab_hint(void);
int  achv_tab_at(int *n);                                      /* the row under the cursor */
void achv_tab_dots(const dk_t *k);   /* the new look */
