/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/font.h"
#include "core/theme.h"

#define TABBAR_TOP_H    52
#define TABBAR_PILLS_H  44
#define TABBAR_FIT       8   /* up to here the row gets smaller to fit; with more tabs it moves with the chosen one */

typedef enum {
    TABBAR_TOP = 0,   /* Keybed text tabs at y + 14 (page-level tabs below the top band) */
    TABBAR_PILLS = 1, /* Same tabs at exactly y (inline filter strip) */
} tabbar_style_t;

typedef struct {
    const char *label;
    int         count; /* < 0 to omit badge; >= 0 renders a count pill */
} tabbar_item_t;

void tabbar_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th,
                   int y, tabbar_style_t style,
                   const tabbar_item_t *items, int count, int active,
                   const char *right_meta);
