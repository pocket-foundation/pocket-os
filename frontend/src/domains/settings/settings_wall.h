/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The wallpaper picker's state, shared by settings_wall.c (buttons) and
 * settings_wall_draw.c (drawing). Entry points: settings_ctrl.h. */
#include "domains/settings/settings_priv.h"
#include "core/wallpaper.h"

#define WP_ADD   (-1)                    /* the "add a photo" tile, last in yours */
#define WP_ITEMS (WALL_SET_MAX + 1)

typedef struct {
    int      tab, sel[WALL_TAB_N], first[WALL_TAB_N];
    int      ids[WP_ITEMS], n;           /* the tab on screen */
    int      sheet, row;                 /* Y options open; its row */
    int      armed;                      /* A was pressed once on "remove my photo" */
    unsigned gen;                        /* wall_gen() ids were read for */
    Uint32   moved;                      /* when the focus last moved: the large picture waits for a rest */
} wallp_t;

enum { WPR_DAILY = 0, WPR_PHOTO, WPR_PLAIN, WPR_REMOVE, WPR_N };   /* option rows; the last one only in yours, on what can go */

extern wallp_t wp;

int  wallp_focus(void);                  /* the focused picture or WP_ADD */
int  wallp_rows(void);                   /* how many option rows there are */
void wallp_page_render(app_ctx_t *ctx, SDL_Renderer *r);
void wallp_sheet_render(app_ctx_t *ctx, SDL_Renderer *r);
void wallp_draw_reset(void);             /* frees every texture */
