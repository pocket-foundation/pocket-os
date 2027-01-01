/* SPDX-License-Identifier: AGPL-3.0-only */
/* Where the tiles of the games shelf stand in the new look, and how the cursor goes between rows of different widths
 * (games_dots_shelf.h): up and down stay under each other, however the tiles on the way are cut. */
#include "core/ui.h"
#include "domains/games/games_dots_shelf.h"
#include "domains/games/games_jump.h"
#include "domains/games/games_ports.h"

#include <stdio.h>
#include <string.h>

#define COLS 16
#define PAGE  3   /* rows in view */

static gd_shelf_t S;
static int g_x = -1, g_x_tab = -1;   /* the column kept while going up and down, in 1/32 of the screen */

static void add(int tab, int w) { S.b[S.n++] = (gd_box_t){(short)tab, 0, 0, (short)w}; }

/* Rows from b[from] on: as many as fit in each, in their order. */
static void rows(int from) {
    gd_box_t q[WALL_TABS];
    int n = S.n - from, out = from, first = S.rows;
    memcpy(q, &S.b[from], (size_t)n * sizeof(*q));
    while (n > 0) {
        int used = 0, at = out;
        for (int i = 0; i < n;) {
            if (used + q[i].w > COLS) break;
            used += q[i].w;
            S.b[out++] = q[i];
            memmove(&q[i], &q[i + 1], (size_t)(--n - i) * sizeof(*q));
        }
        int k = out - at, rest = COLS - used;   /* what is left over is shared, the largest first; many columns stay empty */
        if (S.rows == first || rest <= 2 * k) for (int i = 0; rest > 0; i = (i + 1) % k, --rest) ++S.b[at + i].w;
        for (int i = at, x = 0; i < out; x += S.b[i++].w) { S.b[i].x = (short)x; S.b[i].row = (short)S.rows; }
        ++S.rows;
    }
}

const gd_shelf_t *gd_shelf(void) {
    static unsigned gen;
    static int      tabs = -1;
    int nt = games_wall_tab_count(), pc = games_ports_con();
    if (gen == games_lib_gen() && tabs == nt) return &S;
    gen = games_lib_gen(); tabs = nt;
    S.n = S.rows = 0;
    static const struct { int con, w; } TOOL[] = {{WALL_TAB_FAV, 3}, {WALL_TAB_PICK, 3}, {WALL_TAB_TIME, 3}, {WALL_TAB_COVERS, 2}, {WALL_TAB_SAVES, 3}, {WALL_TAB_REFRESH, 2}};
    for (size_t i = 0; i < sizeof(TOOL) / sizeof(TOOL[0]); ++i)
        for (int t = 0; t < nt; ++t) if (games_wall_tab_con(t) == TOOL[i].con) add(t, TOOL[i].w);
    if (games_wall_no_games()) {   /* one row: Emulation settings and Ports */
        for (int t = 0; t < nt; ++t) if (games_wall_tab_con(t) >= 0) add(t, 3);
        rows(0);
        return &S;
    }
    rows(0);
    int from = S.n, ports = -1;
    for (int t = 0; t < nt; ++t) {   /* in the order of the systems (games_systems.c); the more games, the wider */
        int con = games_wall_tab_con(t), more = 0;
        if (con < 0) continue;
        if (con == pc) { ports = t; continue; }
        for (int o = 0, mine = games_wall_game_count(con); o < nt; ++o) {
            int c = games_wall_tab_con(o), n = c < 0 || c == pc ? -1 : games_wall_game_count(c);
            more += n > mine || (n == mine && o < t);
        }
        add(t, more < 2 ? 4 : more < 6 ? 3 : 2);
    }
    if (ports >= 0) add(ports, 2);
    gd_box_t was[WALL_TABS];
    memcpy(was, S.b, sizeof(was));
    for (int n = S.n, first = S.rows;;) {   /* narrower tiles before a row that is out of sight */
        rows(from);
        int i = n - 1, wide = 3;
        for (int j = from; j < n; ++j) if (was[j].w > wide) wide = was[j].w;
        for (int j = from; j < n && wide == 4; ++j) if (was[j].w == 3) wide = 3;
        while (i >= from && was[i].w != wide) --i;
        if (S.rows <= PAGE || n - from > 2 * COLS / 2 || i < from) break;
        --was[i].w;
        memcpy(S.b, was, sizeof(was));
        S.rows = first;
    }
    return &S;
}

int gd_shelf_at(int tab) {
    const gd_shelf_t *s = gd_shelf();
    for (int i = 0; i < s->n; ++i) if (s->b[i].tab == tab) return i;
    return 0;
}

static int in_row(int row, int x) {   /* the tile of that row under x, else the nearest */
    int best = 0, far = 1 << 20;
    for (int i = 0; i < S.n; ++i) {
        if (S.b[i].row != row) continue;
        int a = 2 * S.b[i].x, e = a + 2 * S.b[i].w, d = x < a ? a - x : x >= e ? x - e + 1 : 0;
        if (d < far) { far = d; best = i; }
    }
    return best;
}

int gd_shelf_move(input_action_t act, int tab) {
    const gd_shelf_t *s = gd_shelf();
    if (s->n < 1) return tab;
    int at = gd_shelf_at(tab), row = s->b[at].row, to = row;
    if (act == ACT_LEFT || act == ACT_RIGHT) {
        at += act == ACT_RIGHT ? 1 : -1;
        return at < 0 || at >= s->n ? tab : s->b[at].tab;
    }
    if (act == ACT_UP || act == ACT_DOWN) to += act == ACT_DOWN ? 1 : -1;
    else if (act == ACT_L1 || act == ACT_L2) to -= PAGE;
    else if (act == ACT_R1 || act == ACT_R2) to += PAGE;
    if (to < 0) to = 0;
    if (to > s->rows - 1) to = s->rows - 1;
    if (to == row) return tab;
    if (g_x_tab != tab) g_x = 2 * s->b[at].x + s->b[at].w;   /* came here sideways: from its middle */
    return g_x_tab = s->b[in_row(to, g_x)].tab;
}

const char *gd_shelf_meta(int tab) {
    static char m[32];
    const gd_shelf_t *s = gd_shelf();
    if (games_wall_no_games()) return NULL;
    if (s->rows <= PAGE) return "Ten dots are all its games";
    snprintf(m, sizeof(m), "Row %d of %d", s->b[gd_shelf_at(tab)].row + 1, s->rows);
    return m;
}
