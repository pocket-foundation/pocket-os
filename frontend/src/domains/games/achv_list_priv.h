/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What achv_list.c hands to its new look (achv_list_dots.c). */
#include "domains/games/achv_data.h"
#include "core/screen.h"

int  achv_dots_fits(void);   /* rows of a page */
void achv_dots_render(app_ctx_t *ctx, SDL_Renderer *r, const achv_set_t *s, const char *title, int sel, int first);
