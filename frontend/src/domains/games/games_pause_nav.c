/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pause menu focus map (docs/ux/02-content-and-utility-apps.md §1.5): the
 * items of the page shown, nothing else. Up / Down walk the list and wrap,
 * Left / Right step between save and load, reset and quit (the new look has them under each other). Media is never a focus stop: it has
 * its own buttons from every item. The position is forgotten when the menu
 * opens. No drawing, no actions: the volume, fast forward and disc rows keep
 * Left / Right to themselves (games_pause.c asks here only for moves). */
#include "domains/games/games_pause_priv.h"

static int g_sel, g_pair, g_end, g_page;   /* g_pair: save or load, g_end: reset or quit, the half last used */

static int pair_of(int row) { return ui_dots() ? 0 : row == R_SAVE || row == R_LOAD ? 1 : row == R_RESET || row == R_QUIT ? 2 : 0; }

void gp_nav_reset(void) {
    g_sel = R_RESUME;
    g_pair = R_SAVE;
    g_end = R_QUIT;
    g_page = 0;
}

int gp_nav_sel(void) { return g_sel; }
int gp_nav_page(void) { return g_page; }

void gp_nav_open(int page) {
    g_page = page;
    g_sel = page ? R_PAGE2 : R_OPTIONS;
}

/* The next shown item; save | load and reset | quit count as one stop each, the half last used. */
static void walk(int d) {
    int lo = g_page ? R_PAGE2 : 0, hi = g_page ? MAIN_LEFT - 1 : R_PAGE2 - 1, row = g_sel;
    do {
        row += d;
        if (row < lo) row = hi;
        if (row > hi) row = lo;
    } while (!gp_row_on(row) || (pair_of(row) && pair_of(row) == pair_of(g_sel)));
    g_sel = pair_of(row) == 1 ? g_pair : pair_of(row) == 2 ? g_end : row;
}

int gp_nav_move(input_action_t act) {
    int was = g_sel;
    if (act == ACT_UP) walk(-1);
    else if (act == ACT_DOWN) walk(1);
    else if (act == ACT_LEFT && g_sel == R_LOAD) g_sel = g_pair = R_SAVE;
    else if (act == ACT_RIGHT && g_sel == R_SAVE) g_sel = g_pair = R_LOAD;
    else if (act == ACT_LEFT && g_sel == R_QUIT) g_sel = g_end = R_RESET;
    else if (act == ACT_RIGHT && g_sel == R_RESET) g_sel = g_end = R_QUIT;
    return g_sel != was;
}
