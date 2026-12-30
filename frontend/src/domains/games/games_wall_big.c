/* SPDX-License-Identifier: AGPL-3.0-only */
/* Console ui cover wall (docs/ux/02-content-and-utility-apps.md §1.1b): a small
 * shelf right of the details panel, cells in the system's usual box shape
 * (favorites: square), every cell the same size, the art whole on its mat; a game
 * without art names itself. The focused game stands large in the panel; here
 * its cover grows with a bar under it, without a title. The next row peeks in
 * and rows glide (MO_SCROLL). Ports are a wall like the others; PortMaster is
 * their first tile, its picture on a plain one. */
#include "core/draw.h"
#include "core/fun.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"
#include "domains/games/games_sysart.h"
#include "domains/games/games_cell.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_look.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_wall_con.h"

#define PEEK 40   /* at least this much of the next row shows */

typedef struct { int ports, cols, cw, ch, gap, pitch, rad, tpx; } wgeo_t;

static wgeo_t geo(int tab) {
    int con = games_wall_tab_con(tab), ratio = con < 0 ? 100 : glook_ratio(con);
    wgeo_t g = {con >= 0 && con == games_ports_con(), ratio > 120 ? 3 : 4, 0, 0, 14, 0, 18, ui_px(20)};
    g.cw = (GW_W - (g.cols - 1) * g.gap) / g.cols;
    g.ch = g.cw * 100 / ratio;
    g.pitch = g.ch + g.gap + (g.ports ? 9 : 0);   /* ports: the focus bar clears the next row */
    return g;
}

int games_wall_big_cols(int tab) { return geo(tab).cols; }

/* ---- cells ---- */

/* PortMaster among its games: its picture on a plain tile. */
static void pm_cell(SDL_Renderer *r, const theme_t *th, SDL_Rect q, int rad) {
    int d = q.h * 42 / 100;
    draw_rrect(r, q.x, q.y, q.w, q.h, rad, th->surface);
    if (!games_sysart_draw(r, games_ports_con(), (SDL_Rect){q.x + (q.w - d) / 2, q.y + (q.h - d) / 2, d, d}))
        games_icon_draw(r, GICON_BAG, 48, q.x + q.w / 2 - 24, q.y + q.h / 2 - 24, th->text);
}

static void draw_cell(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const wgeo_t *g, const game_rom_t *rom) {
    if (games_is_portmaster(rom->path)) { pm_cell(r, th, (SDL_Rect){x, y, g->cw, g->ch}, g->rad); return; }
    const gcell_t c = {g->cw, g->ch, g->rad, 7, 0, ui_px(g->cw < 150 ? 20 : 22)};
    int named = games_cell_named(r, rom);
    games_cell_draw(r, f, th, x, y, &c, rom);
    if (rom->favorite) games_mark_heart(r, th, x + g->cw - 48, named ? y + g->ch - 48 : y + 8, 40);   /* clear of a title */
    if (games_has_spot(rom)) games_mark_play(r, th, x + 8, y + g->ch - 44, 36);
    if (rom->finished) games_mark_done(r, th, x + g->cw - 40, y + g->ch - 40 - named * rom->favorite * 48, 32);
}

static void draw_focus(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, SDL_Rect q, const wgeo_t *g, const game_rom_t *rom) {
    if (!games_is_portmaster(rom->path)) { games_cell_focus(r, f, th, q, g->rad + 2, g->tpx, rom); return; }
    int bw = q.w * 6 / 10;
    pm_cell(r, th, q, g->rad + 2);
    draw_rrect(r, q.x + (q.w - bw) / 2, q.y + q.h + 3, bw, 6, 3, th->inv_fill);
}

/* ---- render ---- */

static motion_t g_scroll;
static int      g_row0, g_last_tab = -1;

void games_wall_big_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab, const wall_ref_t *refs, int n, int sel) {
    wgeo_t g = geo(tab);
    const int top = GW_TOP;
    const game_rom_t *fr = games_wall_rom(&refs[sel]);

    /* edge scrolling by rows (whole rows at the top), the next row peeks in */
    int row = sel / g.cols, rows = (n + g.cols - 1) / g.cols, bot = ui_content_bot();
    int vis = (bot - top - PEEK + 20) / g.pitch;
    if (tab != g_last_tab) g_row0 = 0;
    ui_scroll_follow(&g_row0, row, vis < 1 ? 1 : vis, rows);
    static int last_sel;   /* a page or letter jump lands at once */
    int far = sel - last_sel > g.cols + 1 || last_sel - sel > g.cols + 1;
    if (tab != g_last_tab || far) motion_set(&g_scroll, (float)(g_row0 * g.pitch));
    g_last_tab = tab; last_sel = sel;
    int sc = motion_follow(&g_scroll, g_row0 * g.pitch, MO_SCROLL);

    SDL_Rect keep, clip = {GW_X - 12, GW_TOP - 14, GW_W + 24, bot - (GW_TOP - 14)};
    int had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &keep);
    SDL_RenderSetClipRect(r, &clip);
    static fun_lift_t lift_st;
    int foc_ok = !kb_focus_suppressed(), lift = foc_ok ? fun_lift(&lift_st, sel) : 0;
    for (int i = sc / g.pitch * g.cols; i < n; ++i) {
        int x = GW_X + (i % g.cols) * (g.cw + g.gap), y = top + (i / g.cols) * g.pitch - sc;
        if (y >= bot) break;
        if (y + g.pitch <= GW_TOP - 14) continue;
        const game_rom_t *rom = games_wall_rom(&refs[i]);
        if (i != sel || !foc_ok) draw_cell(r, f, th, x, y, &g, rom);
    }
    int fx = GW_X + (sel % g.cols) * (g.cw + g.gap), fy = top + row * g.pitch - sc + lift;
    int up = g.ports ? 14 : 18;   /* ports grow in their own shape: nothing is cut or framed */
    if (foc_ok) draw_focus(r, f, th, (SDL_Rect){fx - 9, fy - 10, g.cw + 18, g.ch + up}, &g, fr);
    SDL_RenderSetClipRect(r, had ? &keep : NULL);
}
