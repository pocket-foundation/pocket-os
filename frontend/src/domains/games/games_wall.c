/* SPDX-License-Identifier: AGPL-3.0-only */
/* Games walls: the tabs, their names and what each lists (games_wall.h). */
#include "domains/games/games_wall.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/ui.h"
#include "domains/games/games_art.h"
#include "domains/games/games_big.h"
#include "domains/games/games_bios.h"
#include "domains/games/games_cell.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_dots.h"
#include "domains/games/games_fav.h"
#include "domains/games/games_hero.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_jump.h"
#include "domains/games/games_letters.h"
#include "domains/games/games_look.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_rail.h"
#include "domains/games/games_refresh.h"
#include "domains/games/games_rows.h"
#include "domains/games/games_saves.h"
#include "domains/games/games_spot.h"
#include "domains/games/games_sysart.h"
#include "domains/games/games_ui.h"
#include "domains/games/games_view.h"
#include "domains/games/games_wall_con.h"
#include "domains/games/games_wall_mod.h"
#include "core/sprite.h"

#include <string.h>

static int         g_tabcon[WALL_TABS];
static int         g_ntabs = 1;
static signed char g_core[GAMES_CON_COUNT];

void games_wall_rebuild_tabs(void) {
    games_bios_invalidate();   /* new files: everything worked out from them is looked up again */
    games_jump_invalidate();
    games_saves_invalidate();
    games_view_invalidate();
    g_ntabs = 0;
    /* favorites, what to play, play time, emulation settings and covers, then the systems: always there once there are
     * games (a tile that came and went would move the focus); empty, they say how they fill */
    if (!games_wall_no_games()) { g_tabcon[g_ntabs++] = WALL_TAB_FAV; if (ui_console()) g_tabcon[g_ntabs++] = WALL_TAB_PICK; g_tabcon[g_ntabs++] = WALL_TAB_TIME; g_tabcon[g_ntabs++] = WALL_TAB_SAVES; g_tabcon[g_ntabs++] = WALL_TAB_COVERS; }
    else g_tabcon[g_ntabs++] = WALL_TAB_SAVES;   /* an empty card: its Systems tab says which folder is for what */
    if (ui_console()) g_tabcon[g_ntabs++] = WALL_TAB_REFRESH;
    int pc = games_ports_con();
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        g_core[c] = (signed char)games_lib_core_ready(c);
        if (c == pc || games_lib_rom_count(c) <= 0) continue;
        g_tabcon[g_ntabs++] = c;
        games_bios_scan(c);   /* shelf stickers */
    }
    if (pc >= 0 && g_ntabs < WALL_TABS) g_tabcon[g_ntabs++] = pc;   /* always: it hosts the PortMaster installer */
}

int games_wall_tab_count(void) { return g_ntabs; }
int games_wall_tab_con(int tab) { return tab == WALL_TAB_ALONE ? WALL_TAB_REC : (tab >= 0 && tab < g_ntabs) ? g_tabcon[tab] : WALL_TAB_ALL; }
int games_wall_core_ok(int con) { return con >= 0 && con < GAMES_CON_COUNT && g_core[con]; }
const game_rom_t *games_wall_rom(const wall_ref_t *ref) { return &games_lib_roms(ref->con, NULL)[ref->idx]; }

int games_wall_no_games(void) {
    for (int c = 0; c < GAMES_CON_COUNT; ++c) if (games_wall_game_count(c) > 0) return 0;
    return 1;
}

int games_wall_game_count(int con) {
    if (con == WALL_TAB_REC) return games_jump_recent(NULL, WALL_MAX);
    if (con == WALL_TAB_FAV) return games_lib_fav_count();
    if (WALL_TAB_IS_APP(con)) return 0;
    int n = 0;
    const game_rom_t *roms = games_lib_roms(con, &n);
    return n > 0 && con == games_ports_con() && games_is_portmaster(roms[0].path) ? n - 1 : n;
}

const char *games_wall_label(int con) {
    if (con == WALL_TAB_FAV) return "Favorites";
    if (con == WALL_TAB_REC) return "Recents";
    if (con == WALL_TAB_TIME) return "Play Time";
    if (con == WALL_TAB_PICK) return "What to play";
    if (con == WALL_TAB_SAVES) return "Emulation settings";
    if (con == WALL_TAB_COVERS) return "Covers";
    if (con == WALL_TAB_REFRESH) return "Refresh";
    if (con < 0) return "Games";
    return games_lib_console(con)->full_name;
}

const char *games_wall_label_short(int con) {
    static const char *const k[][2] = {
        {"fds", "Famicom Disk"}, {"mastersystem", "Master System"}, {"ngpc", "Neo Geo Color"}, {"gba", "GB Advance"},
        {"gbc", "GB Color"}, {"snes", "Super NES"}, {"gamegear", "Game Gear"}, {"ngp", "Neo Pocket"},
        {"wonderswancolor", "WS Color"},
    };
    for (size_t i = 0; con >= 0 && i < sizeof(k) / sizeof(k[0]); ++i)
        if (strcmp(k[i][0], games_lib_console(con)->folder) == 0) return k[i][1];
    return con == WALL_TAB_SAVES ? "Emulation" : games_wall_label(con);
}

const char *games_wall_tab_short(int tab) {
    int c = games_wall_tab_con(tab);
    return c == WALL_TAB_ALL ? "" : c == WALL_TAB_FAV ? "Favs" : c == WALL_TAB_TIME ? "Play time" : c == WALL_TAB_SAVES ? "Emulation" : c == WALL_TAB_COVERS ? "Covers" : c == WALL_TAB_PICK ? "What to play" : c == WALL_TAB_REFRESH ? "Refresh" : c == games_ports_con() ? "Ports" : games_lib_console(c)->tag;
}

int games_wall_collect(int tab, wall_ref_t *out, int cap) {
    int con = games_wall_tab_con(tab), n = 0;
    if (con == WALL_TAB_REC) return games_jump_recent(out, cap);
    if (con == WALL_TAB_FAV) return games_fav_collect(out, cap);
    if (WALL_TAB_IS_APP(con)) return 0;
    games_lib_roms(con, &n);
    if (n > cap) n = cap;
    for (int i = 0; i < n; ++i) out[i] = (wall_ref_t){(short)con, (short)i};
    return n;
}

void games_wall_shutdown(void) {
    games_refresh_shutdown();
    games_cover_flush();
    games_cell_flush();
    gd_covers_free();
    games_spot_flush();
    games_hero_free();
    games_icon_shutdown();
    games_sysart_shutdown();
    glook_shutdown();
}

void games_wall_empty(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int con, int x, int y, int w, int h) {
    if (con == WALL_TAB_FAV) {   /* a heart tile: the mark it is about */
        int px = ui_console() ? ui_px(32) : 24, bpx = ui_console() ? ui_px(24) : 20, cx = x + w / 2, cy = y + h / 2 - 20, d = 104;
        draw_rrect(r, cx - d / 2, cy - d, d, d, 28, th->surface);
        games_icon_draw(r, GICON_HEART, 48, cx - 24, cy - d / 2 - 24, th->danger_ink);
        font_draw_center(f, r, "No favorites yet", cx, kb_ty(cy + 48, px), px, FONT_SEMIBOLD, th->text);
        font_draw_center(f, r, "Press X on a game to keep it here.", cx, kb_ty(cy + 60 + px, bpx), bpx, FONT_REGULAR, th->muted);
        return;
    }
    if (con == WALL_TAB_SAVES) {   /* modern: beside the rail, before it is opened */
        int cx = x + w / 2, cy = y + h / 2 - 20;
        games_icon_draw(r, GICON_SAVES, 64, cx - 32, cy - 84, th->text);
        font_draw_center(f, r, "Emulation settings", cx, kb_ty(cy + 24, 24), 24, FONT_SEMIBOLD, th->text);
        font_draw_center(f, r, "Save states, BIOS files and systems", cx, kb_ty(cy + 60, 20), 20, FONT_REGULAR, th->muted);
        return;
    }
    if (con == WALL_TAB_COVERS) {
        char t[80];
        int cx = x + w / 2, cy = y + h / 2 - 20;
        games_art_pane_words(t, sizeof(t));
        games_icon_draw(r, GICON_COVERS, 64, cx - 32, cy - 84, th->text);
        font_draw_center(f, r, "Covers", cx, kb_ty(cy + 24, 24), 24, FONT_SEMIBOLD, th->text);
        font_draw_center(f, r, t, cx, kb_ty(cy + 60, 20), 20, FONT_REGULAR, th->muted);
        return;
    }
    int rec = con == WALL_TAB_REC;
    empty_state_t es = {PH_GAMEPAD, rec ? "Nothing played yet" : "No games yet",
                        rec ? "Games you play show up here, newest first." : "Copy games to SD1/roms, then press Y\nand pick Refresh.", NULL, NULL};
    empty_state_render(r, f, th, x, y, w, h, &es);
}

void games_wall_no_games_text(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int cy) {
    int px = ui_console() ? ui_px(32) : 24, bpx = ui_console() ? ui_px(22) : 18, lh = ui_console() ? ui_px(32) : 26;
    font_draw(f, r, "No games yet", x, kb_ty(cy, px), px, FONT_SEMIBOLD, th->text);
    gui_wrap(r, f, "Copy games to SD1/roms, one folder for each system: roms/gba, roms/snes, roms/psx. Emulation settings \xE2\x80\xBA Systems shows them all. Then open Refresh.",
             x, cy + 30, 640, bpx, lh, 5, FONT_REGULAR, th->muted);
}

int games_wall_cols(int tab) { return ui_dots() ? gd_wall_cols(tab) : ui_console() ? games_wall_big_cols(tab) : games_wall_mod_cols(tab); }

void games_wall_render(app_ctx_t *ctx, SDL_Renderer *r, int tab, const wall_ref_t *refs, int n, int sel, int rest) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    games_cover_begin_frame();
    games_spot_begin_frame();
    if (sel >= n) sel = n - 1;
    if (sel < 0) sel = 0;
    if (ui_dots()) { gd_wall_render(ctx, r, tab, refs, n, sel, rest); return; }
    if (!ui_console()) { games_wall_mod_render(ctx, r, tab, refs, n, sel, rest); return; }
    int con = games_wall_tab_con(tab), bot = ui_content_bot();
    games_view_t v = games_view_of(con);
    if (v == GV_BIG && n > 0) { games_big_render(r, f, th, tab, refs, n, sel, rest); return; }   /* its line shows the letters */
    if (games_letters_shown()) games_letters_render(r, f, th, 32, 960, GW_CHIPS);
    else if (tab != WALL_TAB_ALONE) games_wall_chips(r, f, th, tab);
    if (v == GV_PORTS && games_ports_panel_wanted(n)) { games_ports_render_panel(ctx, r, 32, GW_TOP, 960, bot - 14 - GW_TOP); return; }
    if (n <= 0) { games_wall_empty(r, f, th, con, 32, GW_TOP, 960, bot - 14 - GW_TOP); return; }
    games_wall_detail(r, f, th, games_wall_rom(&refs[sel]), con < 0, rest);
    if (v == GV_LIST || v == GV_RECENTS) games_rows_render(r, f, th, v, con, refs, n, sel);
    else games_wall_big_render(r, f, th, tab, refs, n, sel);
}
