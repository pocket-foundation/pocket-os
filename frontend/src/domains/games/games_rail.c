/* SPDX-License-Identifier: AGPL-3.0-only */
/* Systems rail (games_rail.h): ten rows, edge scrolling, a yellow marker on a
 * system that cannot start its games (the header says why). */
#include "domains/games/games_rail.h"
#include "core/icons.h"
#include "core/kb.h"
#include "core/ui.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_wall.h"

#include <stdio.h>

#define RX 24
#define RW 236
#define RY 84
#define RH 56
#define PITCH 60
#define ROWS 10

void games_rail_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab, int focused) {
    static int first;
    int n = games_wall_tab_count();
    ui_scroll_follow(&first, tab, ROWS, n);
    for (int i = first; i < n && i < first + ROWS; ++i) {
        int y = RY + (i - first) * PITCH, cy = y + RH / 2, con = games_wall_tab_con(i), cur = i == tab, rx = RX + RW - 14;
        int foc = cur && focused && !kb_focus_suppressed();
        if (foc) kb_focus_row(r, th, RX, y, RW, RH);
        else if (cur) kb_selected_row(r, th, RX, y, RW, RH);
        char cnt[12];
        int c = games_wall_game_count(con);
        snprintf(cnt, sizeof(cnt), "%d", c);
        if (c > 0) rx -= font_draw_tnum_right(f, r, cnt, rx, kb_ty(cy, 16), 16, FONT_MEDIUM, kb_row_muted(th, foc));
        if (c > 0 && games_sys_block(con)) { kb_marker(r, rx - 20, cy - 5, 10, th->play); rx -= 20; }
        const char *name = games_wall_label(con);
        int w = rx - 10 - (RX + 18);
        if (font_measure(f, name, 18, FONT_SEMIBOLD) > w) name = games_wall_label_short(con);
        font_draw_ellipsis(f, r, name, RX + 18, kb_ty(cy, 18), w, 18, cur ? FONT_SEMIBOLD : FONT_MEDIUM, cur ? kb_row_fg(th, foc) : th->muted);
    }
    /* chevrons: more rows wait above / below */
    int mx = RX + RW / 2;
    if (first > 0) draw_tri(r, mx - 8.0f, 80, mx + 8.0f, 80, (float)mx, 73, th->muted);
    if (first + ROWS < n) draw_tri(r, mx - 8.0f, 687, mx + 8.0f, 687, (float)mx, 694, th->muted);
}
