/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/screen.h"
#include "domains/games/games_library.h"

/* Options (Y) of the games screens, docs/ux/scraper.md §2.1: up to three
 * columns that say what each choice is about: this game, this system, all games.
 * A name opens a page, a verb does it now; the same name means the same page in
 * every column, for more or fewer games (user decision 2026-12-26). */

typedef enum {
    GOPT_NONE = 0,
    GOPT_FAV,            /* add to / remove from favorites */
    GOPT_DONE,           /* mark as finished / as not finished (games_marks.h) */
    GOPT_FRESH,          /* start the focused game from the beginning, not from its auto save */
    GOPT_FIX,            /* fix sheet for the focused game */
    GOPT_ABOUT,          /* about this game (games_about.h) */
    GOPT_COVERS_SYS,     /* the Covers app, on this system */
    GOPT_PICS,           /* how the system is shown (games_view.h): the two it is not */
    GOPT_LIST,
    GOPT_BIG,
    GOPT_PLAY,           /* What to play, of this system (games_suggest.h) */
    GOPT_BIOS,           /* Emulation settings, BIOS files, that system */
    GOPT_COVERS,         /* the Covers app: what is missing, or how far the job is */
    GOPT_BIOS_ALL,       /* Emulation settings, BIOS files: every system, games or not (games_bios_all.c) */
    GOPT_RESCAN,
    GOPT_FIND,           /* search */
} gopt_t;

/* tab_con = the tab (system index or WALL_TAB_*); rom = the focused game, NULL
 * for none (shelf, rail, the PortMaster tile). */
void        games_opts_open(int tab_con, const game_rom_t *rom);
void        games_opts_close(void);
int         games_opts_is_open(void);
/* Handles input while open; returns the picked option (sheet closes) or GOPT_NONE. */
gopt_t      games_opts_on_action(input_action_t act);
void        games_opts_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *games_opts_hint(void);
