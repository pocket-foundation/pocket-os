/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pause menu focus map (docs/ux/02-content-and-utility-apps.md §1.5): the
 * items of the page shown, nothing else. Up / Down walk the list and wrap,
 * Left / Right step between save and load. Media is never a focus stop: it has
 * its own buttons from every item. The position is forgotten when the menu
 * opens. No drawing, no actions: the volume, fast forward and disc rows keep
 * Left / Right to themselves (games_pause.c asks here only for moves). */
#include "domains/games/games_pause_priv.h"

static int g_sel, g_pair, g_page;

void gp_nav_reset(void) {
    g_sel = R_RESUME;
    g_pair = R_SAVE;
    g_page = 0;
}

int gp_nav_sel(void) { return g_sel; }
int gp_nav_page(void) { return g_page; }

void gp_nav_open(int page) {
    g_page = page;
    g_sel = page ? R_PAGE2 : R_OPTIONS;
}

/* The next shown item; save | load count as one stop, the half last used. */
static void walk(int d) {
    int lo = g_page ? R_PAGE2 : 0, hi = g_page ? MAIN_LEFT - 1 : R_PAGE2 - 1, row = g_sel;
    do {
        row += d;
        if (row < lo) row = hi;
        if (row > hi) row = lo;
    } while (!gp_row_on(row) || (row == R_LOAD && g_sel == R_SAVE) || (row == R_SAVE && g_sel == R_LOAD));
    g_sel = row == R_SAVE || row == R_LOAD ? g_pair : row;
}

int gp_nav_move(input_action_t act) {
    int was = g_sel;
    if (act == ACT_UP) walk(-1);
    else if (act == ACT_DOWN) walk(1);
    else if (act == ACT_LEFT && g_sel == R_LOAD) g_sel = g_pair = R_SAVE;
    else if (act == ACT_RIGHT && g_sel == R_SAVE) g_sel = g_pair = R_LOAD;
    return g_sel != was;
}
