/* SPDX-License-Identifier: AGPL-3.0-only */
/* Modern ui: header, cover wall and info strip (games_wall_mod.h). */
#include "domains/games/games_sysart.h"
#include "domains/games/games_wall_mod.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"
#include "domains/games/games_cell.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_hero.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_letters.h"
#include "domains/games/games_look.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_rows.h"
#include "domains/games/games_spot.h"
#include "domains/games/games_ui.h"

#include <stdio.h>
#include <string.h>

#define HEAD_Y  102
#define EMPTY_Y 84
#define EMPTY_B 694
#define STRIP_END 698   /* the info strip's bottom, 10 px under the games */
#define PORT_BOT 536    /* ports: more room for the wall */
#define GAP_X   16
#define GAP_Y   12

typedef struct { int cols, w, h, ports; } mgeo_t;

/* Cells by the system's box shape. */
static mgeo_t geo(int tab) {
    int con = games_wall_tab_con(tab), ratio = con < 0 ? 100 : glook_ratio(con);
    if (games_view_of(con) == GV_PORTS) return (mgeo_t){5, 130, 186, 1};
    if (ratio > 120) return (mgeo_t){4, 167, 119, 0};
    if (ratio > 90) return (mgeo_t){5, 130, 130, 0};
    return ratio > 60 ? (mgeo_t){6, 106, 151, 0} : (mgeo_t){6, 106, 186, 0};
}

int games_wall_mod_cols(int tab) { return geo(tab).cols; }

static int chip(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int cy, const char *t) {
    int w = font_measure(f, t, 16, FONT_SEMIBOLD) + 20;
    draw_rrect(r, x, cy - 14, w, 28, 8, th->play);
    font_draw(f, r, t, x + 10, kb_ty(cy, 16), 16, FONT_SEMIBOLD, th->play_fg);
    return w;
}

static void header(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int con) {
    if (games_letters_shown()) { games_letters_render(r, f, th, GM_X, GM_W, HEAD_Y); return; }
    int n = games_wall_game_count(con), x = GM_X;
    x += font_draw(f, r, games_wall_label(con), x, kb_ty(HEAD_Y, 24), 24, FONT_SEMIBOLD, th->text) + 16;
    char cnt[24];
    snprintf(cnt, sizeof(cnt), "%d game%s", n, n == 1 ? "" : "s");
    x += font_draw(f, r, cnt, x, kb_ty(HEAD_Y + 1, 16), 16, FONT_MEDIUM, th->muted) + 16;
    const char *why = games_sys_block(con);
    if (why) chip(r, f, th, x, HEAD_Y, why);
    if (n <= GAMES_LETTERS_MIN || con == WALL_TAB_REC) return;
    int rx = GM_X + GM_W, w = font_measure(f, "Letter", 16, FONT_MEDIUM);
    font_draw_right(f, r, "Letter", rx, kb_ty(HEAD_Y, 16), 16, FONT_MEDIUM, th->muted);
    kb_keychip(r, f, th, rx - w - 12 - kb_keychip(NULL, f, th, 0, 0, "L2 R2"), HEAD_Y - ui_m()->keycap_h / 2, "L2 R2");
}

/* PortMaster: the store, a dark tile in every theme. */
static void draw_pm(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const mgeo_t *g) {
    draw_rrect(r, x, y, g->w, g->h, 14, th->display_bg);
    if (!games_sysart_draw(r, games_ports_con(), (SDL_Rect){x + 12, y + 12, 64, 64})) {
        draw_rrect(r, x + 12, y + 14, 48, 48, 14, th->play);
        games_icon_draw(r, GICON_BAG, 28, x + 22, y + 24, th->play_fg);
    }
    font_draw_ellipsis(f, r, "PortMaster", x + 12, kb_ty(y + 90, 18), g->w - 20, 18, FONT_BOLD, th->display_ink);
    gui_wrap(r, f, "Get free games", x + 12, kb_ty(y + g->h - 44, 16), g->w - 24, 16, 22, 2, FONT_MEDIUM, th->display_muted);
}

static void cell(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const mgeo_t *g, const gcell_t *c, const game_rom_t *rom) {
    if (games_is_portmaster(rom->path)) { draw_pm(r, f, th, x, y, g); return; }
    games_cell_draw(r, f, th, x, y, c, rom);
    if (rom->favorite) games_mark_heart(r, th, x + g->w - 40, games_cell_named(r, rom) ? y + g->h - 40 : y + 8, 32);
    if (games_has_spot(rom)) games_mark_play(r, th, x + 8, y + g->h - 36, 28);
    if (rom->finished) games_mark_done(r, th, x + g->w - 32, y + g->h - 32 - games_cell_named(r, rom) * rom->favorite * 40, 24);
}

static void covers(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab, const wall_ref_t *refs, int n, int sel) {
    static motion_t scroll;
    static int row0, last_tab = -1, last_sel;
    mgeo_t g = geo(tab);
    int bot = g.ports ? PORT_BOT : GM_BOT;
    const int top = GM_TOP + (g.ports ? 14 : 0);   /* the grown tile stays clear of the heading */
    int pitch = g.h + GAP_Y, vis = ui_rows_fit(bot - top, g.h, GAP_Y), rows = (n + g.cols - 1) / g.cols;
    if (tab != last_tab) row0 = 0;
    ui_scroll_follow(&row0, sel / g.cols, vis, rows);
    int far = sel - last_sel > g.cols + 1 || last_sel - sel > g.cols + 1;
    if (tab != last_tab || far) motion_set(&scroll, (float)(row0 * pitch));
    last_tab = tab; last_sel = sel;
    int sc = motion_follow(&scroll, row0 * pitch, MO_SCROLL);
    SDL_Rect keep, clip = {GM_X - 12, GM_TOP - 22, GM_W + 24, bot - GM_TOP + 22};   /* room for the grown cover */
    int had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &keep);
    SDL_RenderSetClipRect(r, &clip);
    int foc = !kb_focus_suppressed();
    const gcell_t c = {g.w, g.h, 14, 7, 0, g.w < 150 ? 16 : 18};
    for (int i = sc / pitch * g.cols; i < n; ++i) {
        int x = GM_X + i % g.cols * (g.w + GAP_X), y = top + i / g.cols * pitch - sc;
        if (y >= bot) break;
        if (y + g.h <= GM_TOP - 6) continue;
        if (i != sel || !foc) cell(r, f, th, x, y, &g, &c, games_wall_rom(&refs[i]));
    }
    if (sel >= 0 && sel < n) {
        int x = GM_X + sel % g.cols * (g.w + GAP_X), y = top + sel / g.cols * pitch - sc;
        if (!g.ports && foc) games_cell_focus(r, f, th, (SDL_Rect){x - 9, y - 15, g.w + 18, g.h + 15}, 16, 16, games_wall_rom(&refs[sel]));
        else if (foc) {   /* a port: grown over its neighbours above the bar, never a frame */
            SDL_Rect q = kb_pic_rect(x, y, g.w, g.h, GAP_Y);
            mgeo_t b = g;
            b.w = q.w; b.h = q.h;
            gcell_t cb = c;
            cb.w = q.w; cb.h = q.h;
            cell(r, f, th, q.x, q.y, &b, &cb, games_wall_rom(&refs[sel]));
            kb_focus_bar(r, th, x, q.y + q.h, g.w);
        }
    }
    SDL_RenderSetClipRect(r, had ? &keep : NULL);
}

static void add(char *out, size_t cap, const char *t) {
    size_t l = strlen(out);
    if (t[0]) snprintf(out + l, cap - l, "%s%s", l ? " \xC2\xB7 " : "", t);
}

static void add_count(char *out, size_t cap, int n, const char *what) {
    char b[40];
    snprintf(b, sizeof(b), "%d %s%s", n, what, n == 1 ? "" : "s");
    if (n > 0) add(out, cap, b);
}

/* The focused game: its cover whole at the left, its name and what is known, where the
 * player stopped at the right. A port's cover stays on the wall: a lower strip of words. */
static void strip(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const game_rom_t *rom, int name_sys, int ports, int rest) {
    const game_facts_t *k = games_facts(rom, rest);
    int top = ports ? PORT_BOT + 10 : GM_BOT + 10, cy = STRIP_END - 24, x = GM_X + 20, end = GM_X + GM_W - 20, y = top + 10;
    draw_rrect(r, GM_X, top, GM_W, STRIP_END - top, 18, th->surface);
    if (!ports) {
        const SDL_Rect box = {GM_X + 12, top + 12, 176, STRIP_END - top - 24};
        games_hero_draw(r, th, rom, box, 10, 152, rest);
        x = box.x + box.w + 20;
    }
    if (ports && games_is_portmaster(rom->path) && games_sysart_draw(r, rom->con, (SDL_Rect){GM_X + 16, top + 14, 88, 88})) x = GM_X + 124;
    if (games_has_spot(rom)) {
        end = GM_X + GM_W - 12 - SPOT_STRIP_W;
        int sy = top + (STRIP_END - top - SPOT_STRIP_H) / 2;
        if (!games_spot_strip(r, rom, end, sy, rest)) draw_rrect(r, end, sy, SPOT_STRIP_W, SPOT_STRIP_H, 10, th->track);
        end -= 18;
    }
    y += 28 * gui_wrap(r, f, rom->title, x, kb_ty(y + 14, 22), end - x, 22, 28, 2, FONT_SEMIBOLD, th->text);
    char t[160] = "";
    int pm = games_is_portmaster(rom->path);
    if (name_sys || (!ports && !k->meta[0])) add(t, sizeof(t), games_wall_label(rom->con));
    add(t, sizeof(t), pm ? "Get free games" : k->meta);
    if (t[0]) font_draw_ellipsis(f, r, t, x, kb_ty(y + 13, 18), end - x, 18, FONT_MEDIUM, th->muted);
    if (pm) return;
    if (!ports && rom->maker && rom->maker[0]) {
        snprintf(t, sizeof(t), "By %s", rom->maker);
        font_draw_ellipsis(f, r, t, x, kb_ty(y + 39, 18), end - x, 18, FONT_MEDIUM, th->muted);
    }
    t[0] = '\0';
    if (!k->saved && !k->was_played && !rom->finished) add(t, sizeof(t), "Not played yet");
    else if ((!k->saved || k->block || rom->finished) && k->line[0]) { snprintf(t, sizeof(t), "%s", k->line); }
    else if (k->time[0]) { snprintf(t, sizeof(t), "%s played", k->time); }
    add_count(t, sizeof(t), k->slots, "save state");
    if (k->discs > 1) add_count(t, sizeof(t), k->discs, "disc");
    if (k->needs_files && !k->was_played) add(t, sizeof(t), "Needs game files");
    if (k->players[0]) {
        char p[40];
        snprintf(p, sizeof(p), "%s player%s", k->players, strcmp(k->players, "1") ? "s" : "");
        add(t, sizeof(t), p);
    }
    if (!ports && k->sticker[0]) {   /* the chip has its own line: the words are narrower here */
        if (t[0]) font_draw_ellipsis(f, r, t, x, kb_ty(cy - 32, 16), end - x, 16, FONT_MEDIUM, th->muted);
        t[0] = '\0';
    }
    if (k->sticker[0]) x += chip(r, f, th, x, cy, k->sticker) + 14;
    if (rom->favorite) { games_icon_draw(r, GICON_HEART, 22, x, cy - 11, th->danger_ink); x += 36; }
    if (t[0]) font_draw_ellipsis(f, r, t, x, kb_ty(cy, 16), end - x, 16, FONT_MEDIUM, th->muted);
}

void games_wall_mod_render(app_ctx_t *ctx, SDL_Renderer *r, int tab, const wall_ref_t *refs, int n, int sel, int rest) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = games_wall_tab_con(tab);
    games_view_t v = games_view_of(con);
    if (v == GV_PORTS && games_ports_panel_wanted(n)) {
        int y = EMPTY_Y;
        if (games_wall_no_games()) { games_wall_no_games_text(r, f, th, GM_X, HEAD_Y + 6); y += 160; }
        games_ports_render_panel(ctx, r, GM_X, y, GM_W, EMPTY_B - y);
        return;
    }
    if (n <= 0 && con == WALL_TAB_SAVES && games_wall_no_games()) games_wall_no_games_text(r, f, th, GM_X, HEAD_Y + 6);
    if (n <= 0) { games_wall_empty(r, f, th, con, GM_X, EMPTY_Y, GM_W, EMPTY_B - EMPTY_Y); return; }
    header(r, f, th, con);
    if (v == GV_LIST || v == GV_RECENTS) games_rows_render(r, f, th, v, con, refs, n, sel);
    else covers(r, f, th, tab, refs, n, sel);
    strip(r, f, th, games_wall_rom(&refs[sel]), con < 0, v == GV_PORTS, rest);
}
