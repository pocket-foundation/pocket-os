/* SPDX-License-Identifier: AGPL-3.0-only */
/* Console ui cover wall (docs/ux/02-content-and-utility-apps.md §1.1b): a small
 * shelf right of the details panel, cells in the system's usual box shape
 * (favorites: square), every cell the same size, the art whole on its mat; a game
 * without art names itself. The focused game stands large in the panel; here
 * its cover grows with a bar under it, without a title. The next row peeks in
 * and rows glide (MO_SCROLL). Ports: no panel, four slim cells with their titles,
 * the focused one grown and leaning 1.5 degrees (motion on; baked once per
 * focus), PortMaster pinned first as the dark "get more games" tile. */
#include "core/draw.h"
#include "core/fun.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"
#include "domains/games/games_sysart.h"
#include "domains/games/games_cell.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_look.h"
#include "domains/games/games_port_meta.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_ui.h"
#include "domains/games/games_wall_con.h"

#include <stdio.h>
#include <string.h>

#define FOC_ROOM 8   /* the focused cover grows this far down, its title plate starts there */
#define PEEK 40   /* at least this much of the next row shows */

typedef struct { int ports, x0, cols, cw, ch, gap, pitch, rad, tpx; } wgeo_t;

static int is_ports_tab(int tab) { int pc = games_ports_con(); return pc >= 0 && games_wall_tab_con(tab) == pc; }

static wgeo_t geo(int tab) {
    wgeo_t g;
    if (is_ports_tab(tab)) {   /* no details panel: four slim cells across the screen */
        g = (wgeo_t){1, 32, 4, 225, 300, 20, 0, 22, ui_px(20)};
        g.pitch = g.ch + 72;
        return g;
    }
    int con = games_wall_tab_con(tab), ratio = con < 0 ? 100 : glook_ratio(con);
    g = (wgeo_t){0, GW_X, ratio > 120 ? 3 : 4, 0, 0, 14, 0, 18, ui_px(20)};
    g.cw = (GW_W - (g.cols - 1) * g.gap) / g.cols;
    g.ch = g.cw * 100 / ratio;
    g.pitch = g.ch + g.gap;
    return g;
}

int games_wall_big_cols(int tab) { return geo(tab).cols; }

/* ---- cells ---- */

static void pm_bag(SDL_Renderer *r, void *ud) {
    const theme_t *th = ud;
    draw_rrect(r, 0, 0, 76, 76, 22, th->play);
    games_icon_draw(r, GICON_BAG, 42, 17, 17, th->play_fg);
}

/* PortMaster: the store, a dark tile (display colours in every theme). */
static void draw_pm(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const wgeo_t *g) {
    SDL_Color ink = th->display_ink, out = th->bg;
    out.a = 0;   /* clear corners */
    ink.a = 13;
    glook_mat(r, x, y, g->cw, g->ch, g->rad, th->display_bg, GPAT_DOTS, ink, out);
    if (!games_sysart_draw(r, games_ports_con(), (SDL_Rect){x + 18, y + 20, 128, 128}))
        glook_tilted(r, 0x9a6b0001u ^ th->play.r ^ ((Uint32)th->play_fg.r << 8), 76, 76, -6.0f, x + 58, y + 60, th->play,
                     pm_bag, (void *)th);
    int px = ui_px(28), spx = ui_px(20);
    font_draw_ellipsis(f, r, "PortMaster", x + 20, kb_ty(y + g->ch - 82, px), g->cw - 36, px, FONT_BOLD, th->display_ink);
    font_draw_ellipsis(f, r, "Get free games", x + 20, kb_ty(y + g->ch - 35, spx), g->cw - 36, spx, FONT_SEMIBOLD,
                       th->display_muted);
}

/* Overlays that ride on a cover: heart, "you can continue", port runtime, "new". */
static void cover_marks(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const wgeo_t *g,
                        const game_rom_t *rom) {
    if (rom->favorite) games_mark_heart(r, th, x + g->cw - 48, games_cell_named(r, rom) ? y + g->ch - 48 : y + 8, 40);   /* clear of a title */
    if (games_has_spot(rom)) games_mark_play(r, th, x + 8, y + g->ch - 44, 36);
    if (rom->finished) games_mark_done(r, th, x + g->cw - 40, y + g->ch - 40 - games_cell_named(r, rom) * rom->favorite * 48, 32);
    if (!g->ports) return;
    const char *rt = games_port_runtime(rom->path);
    if (rt) {
        int px = ui_px(20), h = px + 14, w = font_measure(f, rt, px, FONT_BOLD) + 20;
        if (w > g->cw - 24) w = g->cw - 24;
        draw_rrect(r, x + 12, y + g->ch - 12 - h, w, h, 10, th->surface);
        font_draw_ellipsis(f, r, rt, x + 22, kb_ty(y + g->ch - 12 - h / 2, px), w - 20, px, FONT_BOLD, th->text);
    }
    if (games_port_is_new(rom->path)) glook_sticker(r, f, x + g->cw - (rom->favorite ? 56 : 10), y + 12, "New", ui_px(20), th->text, th->inv_fg, 0, 4);
}

static void draw_cell(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const wgeo_t *g, const game_rom_t *rom) {
    if (g->ports && games_is_portmaster(rom->path)) { draw_pm(r, f, th, x, y, g); return; }
    const gcell_t c = {g->cw, g->ch, g->rad, 7, 0, ui_px(g->cw < 150 ? 20 : 22)};
    games_cell_draw(r, f, th, x, y, &c, rom);
    cover_marks(r, f, th, x, y, g, rom);
}

typedef struct { SDL_Renderer *r; font_ctx_t *f; const theme_t *th; const wgeo_t *g; const game_rom_t *rom; } foc_t;

/* The focused cover, drawn at (0, 0) for the tilt bake. */
static void foc_draw(SDL_Renderer *r, void *ud) {
    const foc_t *c = ud;
    draw_cell(r, c->f, c->th, 0, 0, c->g, c->rom);
}

/* Focus on a port is never a frame: it grows over its neighbours and leans, and
 * its title sits on the plate (caption()); a tile that names itself gets the bar. */
static void draw_focus(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const wgeo_t *g,
                       const game_rom_t *rom) {
    SDL_Rect q = kb_pic_rect(x, y, g->cw, g->ch, FOC_ROOM);
    wgeo_t b = *g;
    b.cw = q.w; b.ch = q.h;
    foc_t c = {r, f, th, &b, rom};
    int named = games_cell_named(r, rom) || games_is_portmaster(rom->path);
    int art = games_cell_named(r, rom) + 2 * games_cover_pending(rom) + 4 * rom->favorite + 8 * games_has_spot(rom);
    if (named) kb_focus_bar(r, th, x, q.y + q.h + 3, g->cw);
    if (motion_level() == 0) {   /* lean 1.5 degrees: rotated once per focus, a plain blit after */
        Uint32 id = glook_hash(rom->path, (Uint32)art * 977u + (Uint32)games_cover_gen() * 131071u + (Uint32)b.cw * 31u + (Uint32)th->bg.r * 7u + th->text.g);
        glook_tilted(r, id, b.cw, b.ch, -1.5f, q.x + q.w / 2, q.y + q.h / 2, th->bg, foc_draw, &c);
        return;
    }
    draw_cell(r, f, th, q.x, q.y, &b, rom);
}

/* ---- render ---- */

static motion_t g_scroll;
static int      g_row0, g_last_tab = -1;

/* Up to two lines under a port; a tile that names itself has none. */
static void caption(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const wgeo_t *g, const game_rom_t *rom, int foc) {
    if (!g->ports || games_cell_named(r, rom) || games_is_portmaster(rom->path)) return;
    int st = foc ? FONT_BOLD : FONT_SEMIBOLD, lh = ui_px(26);
    SDL_Color c = foc ? th->inv_fg : th->muted;
    int two = gui_wrap(NULL, f, rom->title, 0, 0, g->cw, g->tpx, lh, 2, FONT_BOLD, c) > 1;
    if (foc) {   /* the title's plate, just under the grown cover */
        int ph = (two ? 2 : 1) * lh + 10, py = y + g->ch + FOC_ROOM;
        draw_rrect(r, x - 10, py, g->cw + 20, ph, 14, th->inv_fill);
        if (two) gui_wrap(r, f, rom->title, x, kb_ty(py + 5 + lh / 2, g->tpx), g->cw, g->tpx, lh, 2, st, c);
        else font_draw_ellipsis(f, r, rom->title, x, kb_ty(py + ph / 2, g->tpx), g->cw, g->tpx, st, c);
        return;
    }
    if (two) gui_wrap(r, f, rom->title, x, kb_ty(y + g->ch + 6 + lh / 2, g->tpx), g->cw, g->tpx, lh, 2, st, c);
    else font_draw_ellipsis(f, r, rom->title, x, kb_ty(y + g->ch + 26, g->tpx), g->cw, g->tpx, st, c);
}

void games_wall_big_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab, const wall_ref_t *refs, int n, int sel) {
    wgeo_t g = geo(tab);
    const int top = GW_TOP + (g.ports ? 22 : 0);   /* slim tiles grow further up: room under the tabs */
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

    SDL_Rect keep, clip = {g.x0 - 12, GW_TOP - 14, (g.ports ? 960 : GW_W) + 24, bot - (GW_TOP - 14)};
    int had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &keep);
    SDL_RenderSetClipRect(r, &clip);
    static fun_lift_t lift_st;
    int foc_ok = !kb_focus_suppressed(), lift = foc_ok ? fun_lift(&lift_st, sel) : 0;
    for (int i = sc / g.pitch * g.cols; i < n; ++i) {
        int x = g.x0 + (i % g.cols) * (g.cw + g.gap), y = top + (i / g.cols) * g.pitch - sc;
        if (y >= bot) break;
        if (y + g.pitch <= GW_TOP - 14) continue;
        const game_rom_t *rom = games_wall_rom(&refs[i]);
        int foc = i == sel && foc_ok;
        if (!foc) draw_cell(r, f, th, x, y, &g, rom);
        caption(r, f, th, x, y, &g, rom, foc);
    }
    int fx = g.x0 + (sel % g.cols) * (g.cw + g.gap), fy = top + row * g.pitch - sc + lift;
    if (!g.ports) { if (foc_ok) games_cell_focus(r, f, th, (SDL_Rect){fx - 9, fy - 10, g.cw + 18, g.ch + 18}, g.rad + 2, g.tpx, fr); }
    else if (foc_ok) draw_focus(r, f, th, fx, fy, &g, fr);
    SDL_RenderSetClipRect(r, had ? &keep : NULL);
}
