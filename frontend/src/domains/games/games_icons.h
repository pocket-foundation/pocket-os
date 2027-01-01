/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>

/* Games icons. A system is shown as a pixel badge: its short letters ("PS",
 * "NES", "GBA") in a built-in 5 x 7 pixel face, never a logo or wordmark
 * (user decision 2026-12-13, docs/ux/console-icons.md). The other icons are
 * line drawings (24-unit grid, 2-unit round strokes, one ink). Both are
 * rasterised once per (icon, size) into a white-alpha texture and tinted per
 * draw, like the glyph cache. */

typedef enum {
    GICON_ALL = 0, /* "all games": four tiles */
    GICON_FAV,    /* favorites: a heart */
    GICON_HEART,  /* filled heart (favorite marker) */
    GICON_TIME,   /* play time: three rising bars */
    GICON_SAVES,  /* emulation settings: a chip */
    GICON_COVERS, /* covers: two pictures, one behind the other */
    GICON_BAG,    /* shopping bag with a plus (PortMaster: get more games) */
    GICON_FOLDER, /* folder (bios sheet) */
    GICON_FILE,   /* file (bios sheet) */
    GICON_SWITCH, /* switch game: two arrows, to and fro */
    GICON_CUP,    /* achievements: a cup */
    GICON_DONE,   /* the Y menu (games_opts.c): finished, a tick in a ring */
    GICON_FRESH,  /* from the beginning: an arrow round */
    GICON_PEN,    /* change something */
    GICON_INFO,   /* about */
    GICON_LIST,   /* a list of names */
    GICON_BIG,    /* one large picture between two others */
    GICON_RESCAN, /* two arrows round */
    GICON_FIND,   /* a magnifier */
    GICON_CARDS,  /* what to play: two cards */
    GICON_STAR,   /* four points: something new */
    GICON_CLOCK,
    GICON_COUNT    /* values from here on are system badges (GICON_COUNT + system index) */
} games_icon_t;

/* Badge for a system index (games_systems.c); GICON_ALL when out of range. */
games_icon_t games_icon_for_con(int con_idx);
/* Icon for a wall tab console value (WALL_TAB_ALL / WALL_TAB_FAV / system). */
games_icon_t games_icon_for_tab_con(int tab_con);
const char  *games_icon_text(int con_idx);   /* the badge's letters ("PS", "SNES") */
/* Draw `icon` px x px with its top-left at (x, y) in colour c. */
void games_icon_draw(SDL_Renderer *r, games_icon_t icon, int px, int x, int y, SDL_Color c);
/* Same, centred in a w x h box: badges are wider than tall, so give them a
 * wide box (a line icon is drawn square, min(w, h)). */
void games_icon_draw_box(SDL_Renderer *r, games_icon_t icon, int w, int h, int x, int y, SDL_Color c);
/* The 7 rows of a letter or digit of the pixel face (bit 4 = left column), NULL = not in it. */
const unsigned char *games_icon_glyph(char ch);
/* Frees the cached textures (before the renderer goes away). */
void games_icon_shutdown(void);
