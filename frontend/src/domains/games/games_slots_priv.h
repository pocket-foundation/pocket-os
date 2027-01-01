/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What games_slots.c (list, buttons) hands to its new look (games_slots_dots.c). */
#include "core/screen.h"

enum { GS_ARM_NONE = 0, GS_ARM_OVERWRITE, GS_ARM_DELETE };
typedef struct { int save, sel, cell, arm, n; const int *ids; const char *name; } gs_view_t;

void gs_name(int slot, char *out, size_t cap);
void gs_dots_list(const int *ids, int n, int fresh);   /* the list was made again */
void gs_dots_render(app_ctx_t *ctx, SDL_Renderer *r, const gs_view_t *v);
