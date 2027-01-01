/* SPDX-License-Identifier: AGPL-3.0-only */
/* Recents and list rows (games_rows.h). */
#include "domains/games/games_rows.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"
#include "domains/games/games_cell.h"
#include "domains/games/games_dots.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_spot.h"
#include "domains/games/games_ui.h"
#include "domains/games/games_wall_con.h"
#include "domains/games/games_wall_mod.h"

#include <stdio.h>

typedef struct { int x, w, top, bot, h, pitch, px, px2; } rgeo_t;

static rgeo_t geo(games_view_t v) {
    int rec = v == GV_RECENTS;
    if (!ui_console()) return (rgeo_t){GM_X, GM_W, GM_TOP, GM_BOT, rec ? 84 : 56, rec ? 90 : 58, 20, 16};
    int h = ui_px(rec ? 96 : 68);
    return (rgeo_t){GW_X, GW_W, GW_TOP, ui_content_bot(), h, h + (rec ? 8 : 4), ui_px(rec ? 26 : 22), ui_px(20)};
}

int games_rows_page(games_view_t v) {
    if (ui_dots()) return gd_rows_page();
    rgeo_t g = geo(v);
    return ui_rows_fit(g.bot - g.top, g.h, g.pitch - g.h);
}

static SDL_Color heart_ink(const theme_t *th, int foc) { return kb_row_focused(foc) ? th->danger : th->danger_ink; }

static void recent_row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const rgeo_t *g, int y, const game_rom_t *rom, int foc) {
    int con = ui_console(), px = g->x + (con ? 15 : 12), tx = px + SPOT_W + (con ? 18 : 16);
    int py = y + (g->h - SPOT_H) / 2, rx = g->x + g->w - (con ? 20 : 16);
    const gcell_t box = {SPOT_W, SPOT_H, 10, 3, 0, 0};
    int got = games_has_spot(rom) ? games_spot_small(r, rom, px, py) : 0;
    if (got < 0) games_cell_mat(r, th, px, py, &box, rom->con);
    else if (!got) games_cell_draw(r, f, th, px, py, &box, rom);
    if (rom->favorite) {
        games_icon_draw(r, GICON_HEART, 24, g->x + g->w - 44, y + g->h / 2 - 12, heart_ink(th, foc));
        rx -= 40;
    }
    font_draw_ellipsis(f, r, rom->title, tx, kb_ty(y + g->h * 33 / 96, g->px), rx - tx, g->px, FONT_SEMIBOLD, kb_row_fg(th, foc));
    char when[48], tail[56] = "";   /* the time is never cut: the system gives way */
    games_when_text(rom, when, sizeof(when));
    if (when[0]) snprintf(tail, sizeof(tail), " \xC2\xB7 %s", when);
    int tw = tail[0] ? font_measure(f, tail, g->px2, FONT_SEMIBOLD) : 0, ty = kb_ty(y + g->h * 66 / 96, g->px2);
    const char *sys = games_wall_label(rom->con);
    if (font_measure(f, sys, g->px2, FONT_SEMIBOLD) > rx - tx - tw) sys = games_wall_label_short(rom->con);
    tx += font_draw_ellipsis(f, r, sys, tx, ty, rx - tx - tw, g->px2, FONT_SEMIBOLD, kb_row_muted(th, foc));
    if (tail[0]) font_draw(f, r, tail, tx, ty, g->px2, FONT_SEMIBOLD, kb_row_muted(th, foc));
}

static void list_row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const rgeo_t *g, int y, const game_rom_t *rom, int foc) {
    int con = ui_console(), tx = g->x + (con ? 24 : 16), rx = g->x + g->w - 18, cy = y + g->h / 2, d = con ? 30 : 24;
    if (games_has_spot(rom)) { games_mark_play(r, th, rx - d, cy - d / 2, d); rx -= d + 10; }
    if (rom->favorite) { games_icon_draw(r, GICON_HEART, 24, rx - 24, cy - 12, heart_ink(th, foc)); rx -= 34; }
    font_draw_ellipsis(f, r, rom->title, tx, kb_ty(cy, g->px), rx - 6 - tx, g->px, con && foc ? FONT_BOLD : FONT_SEMIBOLD, kb_row_fg(th, foc));
}

void games_rows_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, games_view_t v, int tab_con,
                       const wall_ref_t *refs, int n, int sel) {
    static motion_t   scroll;
    static kb_slide_t slide;
    static int        row0, last_sel = -1, last_tab = -100, last_n;
    rgeo_t g = geo(v);
    if (tab_con != last_tab || n != last_n) {
        if (tab_con != last_tab) row0 = 0;
        scroll.init = 0;
        last_sel = -1;
        last_tab = tab_con; last_n = n;
    }
    ui_scroll_follow(&row0, sel, games_rows_page(v), n);
    if (gui_slide_hold(&slide, &scroll, &last_sel, sel, 3)) motion_set(&scroll, (float)(row0 * g.pitch));
    int sc = motion_follow(&scroll, row0 * g.pitch, MO_SCROLL);
    SDL_Rect keep, clip = {g.x - 12, g.top - 8, g.w + 24, g.bot - g.top + 8};
    int had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &keep);
    SDL_RenderSetClipRect(r, &clip);
    if (sel >= 0 && sel < n) kb_focus_slide(r, th, &slide, g.x, g.top + sel * g.pitch - sc, g.w, g.h);
    int first = sc / g.pitch;
    for (int i = first > 0 ? first : 0; i < n; ++i) {
        int y = g.top + i * g.pitch - sc;
        if (y >= g.bot) break;
        if (y + g.h <= g.top - 8) continue;
        const game_rom_t *rom = games_wall_rom(&refs[i]);
        int foc = i == sel && !kb_focus_suppressed();
        if (v == GV_RECENTS) recent_row(r, f, th, &g, y, rom, foc);
        else list_row(r, f, th, &g, y, rom, foc);
    }
    SDL_RenderSetClipRect(r, had ? &keep : NULL);
}
