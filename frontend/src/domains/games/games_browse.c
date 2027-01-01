/* SPDX-License-Identifier: AGPL-3.0-only */
/* Browsing the library: cursor, buttons, hints (games_browse.h). */
#include "domains/games/saves_app.h"
#include "domains/games/games_browse.h"
#include "core/kb.h"
#include "core/recents.h"
#include "core/ui.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/games/games_about.h"
#include "domains/games/games_art.h"
#include "domains/games/games_big.h"
#include "domains/games/games_bios.h"
#include "domains/games/games_dash.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_dots_shelf.h"
#include "domains/games/games_fav.h"
#include "domains/games/games_hero.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_jump.h"
#include "domains/games/games_letters.h"
#include "domains/games/games_look.h"
#include "domains/games/games_open.h"
#include "domains/games/games_opts.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_prompt.h"
#include "domains/games/games_rail.h"
#include "domains/games/games_reel.h"
#include "domains/games/games_refresh.h"
#include "domains/games/games_rows.h"
#include "domains/games/games_suggest.h"
#include "domains/games/games_sysgrid.h"
#include "domains/games/games_view.h"

#include <stdio.h>
#include <string.h>

static int        g_tab;                          /* the tab the shelf, chips or rail point at */
static int        g_before;                       /* the tab Games goes back to after Recents */
static int        g_shown;                        /* the tab g_refs lists (modern: follows when the rail rests) */
static int        g_rail;                         /* modern: the d-pad is in the systems rail */
#define CUR0 8                                    /* WALL_TAB_REFRESH, the lowest tab value, = 0 */
static int        g_cur[GAMES_CON_COUNT + CUR0];  /* cursor per tab value */
static wall_ref_t g_refs[WALL_MAX];
static int        g_n;

static int *cur(void) { return &g_cur[games_wall_tab_con(g_shown) + CUR0]; }
static int  tab_con(void) { return games_wall_tab_con(g_tab); }
static int  on_ports(void) { return games_ports_con() >= 0 && tab_con() == games_ports_con(); }
static int  on_time(void) { return tab_con() == WALL_TAB_TIME; }
static int  on_pick(void) { return tab_con() == WALL_TAB_PICK; }
/* Emulation settings and Covers have a tile here and a screen of their own. */
static domain_id_t own_screen(void) { return tab_con() == WALL_TAB_SAVES ? DOMAIN_SAVES : tab_con() == WALL_TAB_COVERS ? DOMAIN_COVERS : DOMAIN_GAMES; }
static int  no_wall(int tab) { return WALL_TAB_IS_APP(games_wall_tab_con(tab)); }
static int  in_rail(void) { return g_rail && !ui_console(); }

int games_browse_alone(void) { return g_tab == WALL_TAB_ALONE; }
int games_browse_cards(void) { return on_pick() && !games_sysgrid_shown(); }
int games_browse_full(void) { return games_browse_alone() && ui_console() && g_n > 0 && !games_sysgrid_shown(); }

static void refresh(void) {
    if (!games_browse_alone() && g_tab >= games_wall_tab_count()) g_tab = 0;
    g_shown = g_tab;
    g_n = games_wall_collect(g_shown, g_refs, WALL_MAX);
    int *s = cur();
    if (*s >= g_n) *s = g_n - 1;
    if (*s < 0) *s = 0;
}

/* The focused game: none on the shelf, in the rail, or on the PortMaster tile. */
static const wall_ref_t *focused(void) {
    if (on_pick() && !games_sysgrid_shown()) return games_suggest_ref();
    if (g_n <= 0 || games_sysgrid_shown() || in_rail() || (on_ports() && games_ports_panel_wanted(g_n))) return NULL;
    const wall_ref_t *f = &g_refs[*cur()];
    return games_is_portmaster(games_wall_rom(f)->path) ? NULL : f;
}

static const game_rom_t *focused_rom(void) { const wall_ref_t *f = focused(); return f ? games_wall_rom(f) : NULL; }

/* "Opening a system": stat + (cached) MD5 of its BIOS files, never while scrolling games. */
static void scan_bios(void) { if (tab_con() >= 0 && games_bios_sys_status(tab_con()) == BIOS_SYS_UNKNOWN) games_bios_scan(tab_con()); }

static void go_tab(int t) {
    g_tab = t;
    if (on_time()) games_dash_stale();
    games_fav_relist();   /* leaving favorites: what was removed goes now */
    games_letters_hide();
    games_ports_peek_off();
}

static int tab_of(int con) {
    if (con == WALL_TAB_REC) return WALL_TAB_ALONE;
    for (int t = 0; t < games_wall_tab_count(); ++t) if (games_wall_tab_con(t) == con) return t;
    return -1;
}

void games_browse_rescan(void) {   /* the tab and the game stay under the cursor, wherever they moved */
    char path[sizeof(((game_rom_t *)0)->path)] = "";
    int con = tab_con();
    if (g_n > 0 && g_shown == g_tab) snprintf(path, sizeof(path), "%s", games_wall_rom(&g_refs[*cur()])->path);
    if (games_prompt_open() == PROMPT_BIOS) games_prompt_close();   /* its game indexes the old list */
    games_about_close();
    games_dash_stale();
    games_lib_rescan();
    games_wall_rebuild_tabs();
    int t = tab_of(con);
    g_tab = t < 0 ? 0 : t;
    refresh();
    for (int i = 0; path[0] && i < g_n; ++i) if (!strcmp(games_wall_rom(&g_refs[i])->path, path)) { *cur() = i; break; }
}

void games_browse_enter(int from_outside, int from_home) {
    static int opened;
    if (from_outside && games_browse_alone()) g_tab = g_before;
    games_browse_rescan();
    if (from_outside) { games_refresh_cancel(); games_sysgrid_show(1); games_dash_reset(); games_suggest_close(); g_rail = 0; }
    if (from_home && ui_console()) { opened = 1; go_tab(0); refresh(); return; }   /* every time (the owner, 2026-12-28) */
    if (opened) return;
    opened = 1;   /* the first time: the first system */
    g_tab = 0;
    if (!games_wall_no_games())
        while (g_tab < games_wall_tab_count() - 1 && tab_con() < 0) ++g_tab;
    refresh();
}

static int find(const char *path, wall_ref_t *ref) {
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        int n = 0;
        const game_rom_t *roms = games_lib_roms(c, &n);
        for (int i = 0; i < n; ++i) {
            if (strcmp(roms[i].path, path) != 0) continue;
            *ref = (wall_ref_t){(short)c, (short)i};
            return 1;
        }
    }
    return 0;
}

int games_browse_focus(const char *path, wall_ref_t *ref) {
    if (!find(path, ref)) return 0;
    games_browse_show(ref->con, ref->idx);
    return 1;
}

void games_browse_show(int con, int sel) {
    int t = tab_of(con);
    if (t < 0) return;
    go_tab(t);
    games_sysgrid_show(0);
    g_rail = 0;
    refresh();
    *cur() = sel;
    refresh();
}

void games_browse_follow(const wall_ref_t *ref) {
    if (games_browse_alone() || no_wall(g_tab)) return;
    refresh();
    for (int i = 0; i < g_n; ++i) if (g_refs[i].con == ref->con && g_refs[i].idx == ref->idx) { games_sysgrid_show(0); *cur() = i; return; }   /* favorites, or the same system */
    wall_ref_t at;
    games_browse_focus(games_wall_rom(ref)->path, &at);
}

void games_browse_recents(void) {
    if (!games_browse_alone()) g_before = g_tab;
    games_browse_show(WALL_TAB_REC, 0);
    games_reel_enter(0, REEL_SLIDE);
}

void games_browse_cursor(int *con, int *sel) { *con = tab_con(); *sel = *cur(); }
void games_browse_played(void) { if (tab_con() == WALL_TAB_REC) g_cur[WALL_TAB_REC + CUR0] = 0; }
int  games_browse_modal(void) { return games_opts_is_open() || games_about_is_open() || games_dash_modal() || games_art_overlay_open(); }

/* ---- buttons ---- */

static void toggle_fav(app_ctx_t *ctx) {
    const wall_ref_t *f = focused();
    if (!f) return;
    int on = !games_wall_rom(f)->favorite;
    if (games_fav_set(f->con, f->idx, on) != 0) shell_toast(ctx, "Couldn't save favorites", 1);
    else shell_toast(ctx, on ? "Added to favorites" : "Removed from favorites", 0);
}

static void toggle_done(app_ctx_t *ctx) {
    const wall_ref_t *f = focused();
    if (!f) return;
    const game_rom_t *rom = games_wall_rom(f);
    const char *rel = games_lib_rel(rom);
    if (rel) games_done_toggle(ctx, games_lib_console(rom->con)->folder, rel);
}

static void on_option(app_ctx_t *ctx, gopt_t o) {
    const wall_ref_t *f = focused();
    switch (o) {
    case GOPT_NONE:     break;
    case GOPT_FAV:      toggle_fav(ctx); break;
    case GOPT_DONE:     toggle_done(ctx); break;
    case GOPT_FRESH:    if (f) game_overlay_launch(ctx, f, 1); break;
    case GOPT_ABOUT:    if (f) games_about_open(games_wall_rom(f)); break;
    case GOPT_PICS:     games_view_set(tab_con(), GV_COVERS); break;
    case GOPT_LIST:     games_view_set(tab_con(), GV_LIST); break;
    case GOPT_BIG:      games_view_set(tab_con(), GV_BIG); break;
    case GOPT_PLAY:     { int c = tab_con(); go_tab(tab_of(WALL_TAB_PICK)); games_sysgrid_show(0); refresh(); games_suggest_open(c); break; }
    case GOPT_BIOS:     saves_app_open_bios(ctx, tab_con()); break;
    case GOPT_BIOS_ALL: saves_app_open_bios(ctx, -1); break;
    case GOPT_RESCAN:   games_refresh_now(ctx, games_browse_rescan); break;
    case GOPT_FIND:     shell_push(ctx, DOMAIN_SEARCH); break;
    default:            games_art_option(ctx, o, tab_con(), f); break;
    }
}

static void on_shelf(app_ctx_t *ctx, input_action_t act) {   /* console ui: the focused tile is the tab */
    int a = games_sysgrid_on_action(act, &g_tab);
    const games_jump_t *j = games_jump_get();
    if (a == SG_LEAVE) shell_back(ctx);
    else if (a == SG_OPEN && own_screen() != DOMAIN_GAMES) { shell_push(ctx, own_screen()); if (ui_dots()) gd_shelf_page(g_tab, 0); }
    else if (a == SG_OPEN && tab_con() == WALL_TAB_REFRESH) games_refresh_start();
    else if (a == SG_OPEN) { games_sysgrid_show(0); go_tab(g_tab); refresh(); scan_bios(); if (on_pick()) games_suggest_open(-1); }
    else if (a == SG_X && games_sysgrid_x_ports(g_tab)) {   /* X: portmaster; not there yet: its panel explains */
        if (games_ports_open_pm(ctx) == 2) { games_sysgrid_show(0); refresh(); }
    }
    else if (a == SG_X && j->ok) game_overlay_launch(ctx, &(wall_ref_t){(short)j->con, (short)j->idx}, 0);   /* the last game */
    else if (act == ACT_SEC) games_opts_open(tab_con(), NULL);
    else if (a == SG_MOVED) refresh();
}

static void on_rail(app_ctx_t *ctx, input_action_t act) {
    int t = g_tab + (act == ACT_DOWN) - (act == ACT_UP);
    if (act == ACT_SEC) { games_opts_open(tab_con(), NULL); return; }
    if (t != g_tab && t >= 0 && t < games_wall_tab_count()) go_tab(t);   /* the games follow when it rests */
    if (act != ACT_CONFIRM && act != ACT_RIGHT) return;
    if (own_screen() != DOMAIN_GAMES) { shell_push(ctx, own_screen()); return; }
    refresh();
    scan_bios();
    if (g_n > 0 || on_ports() || (on_time() && games_dash_any())) g_rail = 0;
}

static void on_dpad(input_action_t act) {
    if (games_browse_full()) { *cur() += (act == ACT_RIGHT) - (act == ACT_LEFT); refresh(); return; }
    games_view_t v = games_view_of(tab_con());
    int rows = v == GV_LIST || v == GV_RECENTS, cols = rows ? 1 : games_wall_cols(g_tab), *s = cur(), con = ui_console();
    int page = rows && con ? games_rows_page(v) : 1;
    if (v == GV_BIG && (act == ACT_UP || act == ACT_DOWN)) { *s += act == ACT_DOWN ? GAMES_BIG_JUMP : -GAMES_BIG_JUMP; refresh(); return; }
    if (act == ACT_LEFT && !con && games_browse_alone()) return;
    if (act == ACT_LEFT && !con && (rows || *s % cols == 0)) { g_rail = 1; games_letters_hide(); return; }
    if (act == ACT_LEFT)       *s -= page;
    else if (act == ACT_RIGHT) *s += rows && !con ? 0 : page;
    else if (act == ACT_UP)    { if (*s >= cols) *s -= cols; }
    else if (act == ACT_DOWN)  *s += cols;
    else if ((act == ACT_L2 || act == ACT_R2) && v != GV_RECENTS) *s = games_letters_press(g_refs, g_n, *s, act);
    if (act != ACT_L2 && act != ACT_R2) games_letters_hide();
    refresh();   /* keeps the cursor inside the list */
}

static void action(app_ctx_t *ctx, input_action_t act);

/* The new look: a page opened from a tile of the shelf grows out of it, and goes back into it. */
void games_browse_action(app_ctx_t *ctx, input_action_t act) {
    int was = games_sysgrid_shown(), tab = g_tab;
    action(ctx, act);
    if (!ui_dots() || was == games_sysgrid_shown()) return;
    gd_shelf_page(was ? tab : g_tab, !was);
}

void games_browse_back(domain_id_t from) { if (ui_dots() && games_sysgrid_shown() && from == own_screen()) gd_shelf_page(g_tab, 1); }

int games_browse_damage(SDL_Rect *out) { return !ui_dots() ? 0 : games_sysgrid_shown() ? gd_shelf_damage(g_tab, out) : gd_wall_damage(out); }

static void action(app_ctx_t *ctx, input_action_t act) {
    if (games_opts_is_open()) { on_option(ctx, games_opts_on_action(act)); return; }
    if (games_about_is_open()) {
        wall_ref_t ref;
        if (games_about_on_action(act) && find(games_about_path(), &ref)) game_overlay_launch(ctx, &ref, 0);
        return;
    }
    if (games_art_overlay_open()) { games_art_overlay_action(ctx, act); return; }
    if (games_refresh_active()) { games_refresh_action(act); return; }
    if (games_sysgrid_shown()) { on_shelf(ctx, act); return; }
    if (g_shown != g_tab && act != ACT_UP && act != ACT_DOWN) refresh();
    if (on_time() && !in_rail()) {
        int a = games_dash_action(ctx, act);
        if (a == DASH_RAIL) g_rail = 1;
        else if (a == DASH_BACK) games_sysgrid_show(1);
        return;
    }
    if (on_pick()) {
        if (act == ACT_SEC) { if (focused()) { games_marks_poll(); games_opts_open(WALL_TAB_PICK, focused_rom()); } }
        else if (games_suggest_action(ctx, act) == SUGGEST_BACK) { games_suggest_close(); games_sysgrid_show(1); }
        return;
    }
    if (act == ACT_BACK) {
        if (on_ports() && games_ports_on_action(ctx, act, g_n, *cur())) return;
        games_letters_hide();
        if (ui_console() && !games_browse_alone()) { games_fav_relist(); games_sysgrid_show(1); }
        else shell_back(ctx);
        return;
    }
    if (act == ACT_L1 || act == ACT_R1) {
        if (games_browse_alone()) return;
        int nt = games_wall_tab_count(), d = act == ACT_R1 ? 1 : nt - 1, t = (g_tab + d) % nt;
        while (ui_console() && no_wall(t)) t = (t + d) % nt;
        if (!ui_console() && no_wall(t)) g_rail = 1;        /* there L1 / R1 are its lists */
        go_tab(t);
        refresh();
        scan_bios();
        return;
    }
    if (in_rail()) { on_rail(ctx, act); return; }
    if (act == ACT_SEC || act == ACT_CTX) games_marks_poll();   /* a browser may have changed a mark */
    refresh();
    if (act == ACT_SEC) { games_opts_open(tab_con(), focused_rom()); return; }
    if (on_ports() && act != ACT_CTX && games_ports_on_action(ctx, act, g_n, *cur())) return;
    if (g_n <= 0) { if (act == ACT_LEFT && !ui_console() && !games_browse_alone()) g_rail = 1; return; }
    if (act == ACT_CONFIRM) game_overlay_launch(ctx, &g_refs[*cur()], 0);
    else if (act == ACT_CTX) { if (!games_browse_full()) toggle_fav(ctx); }   /* in Y there */
    else on_dpad(act);
}

/* ---- drawing ---- */

void games_browse_render(app_ctx_t *ctx, SDL_Renderer *r, int sheet_open) {
    games_hero_gone();
    if (games_refresh_tick()) { games_browse_rescan(); games_refresh_done(); }
    if (own_screen() != DOMAIN_GAMES || tab_con() == WALL_TAB_REFRESH) { g_rail = 1; games_sysgrid_show(1); }   /* nothing to stand in: its row or its tile */
    int sheet = sheet_open || games_browse_modal(), rail = in_rail(), rest;
    if (sheet) games_letters_hide();
    else if (on_ports() && games_ports_take_done()) games_browse_rescan();   /* PortMaster is there now: its tile too */
    if (rail) {
        rest = games_rest((Uint32)g_tab + 1u);
        if (rest || g_shown >= games_wall_tab_count()) refresh();
    } else {
        refresh();
        if (!games_sysgrid_shown()) *cur() = games_letters_tick(g_refs, g_n, *cur());
        rest = games_rest(g_n > 0 ? glook_hash(games_wall_rom(&g_refs[*cur()])->path, (Uint32)g_tab) : 0);
    }
    if (games_leave_active()) rest = 1;   /* back from a game: complete at once */
    if (sheet) kb_focus_suppress(1);
    if (games_sysgrid_shown()) { if (ui_dots()) gd_shelf_render(ctx, r, g_tab, rest); else { games_sysgrid_render(ctx, r, g_tab); if (games_refresh_active()) games_refresh_panel(ctx, r); } }
    else {
        if (!ui_console() && !games_browse_alone()) games_rail_render(r, app_font(ctx), app_theme(ctx), g_tab, rail);
        if (rail) kb_focus_suppress(1);
        if (games_wall_tab_con(g_shown) == WALL_TAB_TIME) games_dash_render(ctx, r);
        else if (on_pick()) games_suggest_render(ctx, r);
        else if (games_browse_full()) games_reel_draw(ctx, r, g_refs, g_n, *cur(), -1, sheet ? "" : games_browse_hint(ctx));
        else games_wall_render(ctx, r, g_shown, g_refs, g_n, *cur(), rest);
        if (rail) kb_focus_suppress(0);
    }
    if (!sheet) return;
    kb_focus_suppress(0);
    games_opts_render(ctx, r);
    games_dash_sheet_render(ctx, r);
    games_about_render(ctx, r);
    games_art_overlay_render(ctx, r);
}

/* ---- hint bar and breadcrumb ---- */

const char *games_browse_hint(const app_ctx_t *ctx) {
    static char h[128];
    if (games_opts_is_open()) return games_opts_hint();
    if (games_about_is_open()) return games_about_hint();
    if (games_art_overlay_open()) return games_art_overlay_hint();
    if (games_refresh_active()) return games_refresh_hint();
    if (games_sysgrid_shown()) return shell_hint_home(ctx, games_sysgrid_hint(g_tab));
    if (in_rail() && on_time()) return shell_hint_home(ctx, games_dash_any() ? "[A] Open  [Y] Options  [B] Back" : "[Y] Options  [B] Back");
    if (in_rail() && own_screen() != DOMAIN_GAMES) return shell_hint_home(ctx, "[A] Open  [Y] Options  [B] Back");
    if (in_rail()) return shell_hint_home(ctx, "[A] Games  [Y] Options  [B] Back");
    if (on_time()) return games_dash_hint();
    if (on_pick()) return games_suggest_hint();
    int con = ui_console();
    const game_rom_t *rom = focused_rom();
    if (games_browse_full() && rom) {
        snprintf(h, sizeof(h), "[A] %s  [Y] Options  [B] Back", games_block(rom) ? "Why" : games_will_continue(rom) ? "Continue" : "Play");
        return shell_hint_home(ctx, h);
    }
    const char *sys = con || games_browse_alone() ? "" : "[L1 R1] System  ";
    if (on_ports() && games_ports_panel_wanted(g_n)) return con ? games_ports_hint() : shell_hint_home(ctx, games_ports_hint());
    if (on_ports() && !rom) snprintf(h, sizeof(h), "[A] Open  [Y] Options  %s[B] Back", sys);   /* PortMaster itself */
    else if (!rom) snprintf(h, sizeof(h), "[Y] Options  %s[B] Back", sys);
    else snprintf(h, sizeof(h), "[A] %s  [X] Favorite  %s[Y] Options  %s[B] Back",
                  games_block(rom) ? "Why" : games_will_continue(rom) ? "Continue" : "Play", ui_dots() ? "[L2 R2] Letter  " : "", sys);
    return con ? h : shell_hint_home(ctx, h);
}

const char *games_browse_meta(const app_ctx_t *ctx) {
    static char m[32];
    if (games_art_meta()) return games_art_meta();
    if (games_browse_modal()) return ui_dots() && games_opts_is_open() ? "A name opens a page" : NULL;   /* no counter under a sheet (GM-22) */
    if (games_sysgrid_shown() && games_sysgrid_last(ctx, g_tab)) return games_sysgrid_last(ctx, g_tab);
    if (ui_dots()) return gd_meta(g_shown, *cur(), g_n);
    if (games_sysgrid_shown() || in_rail()) snprintf(m, sizeof(m), "%d / %d", g_tab + 1, games_wall_tab_count());
    else if (on_time()) return games_dash_meta();
    else if (g_n > 0) snprintf(m, sizeof(m), "%d / %d", *cur() + 1, g_n);
    else return NULL;
    return m;
}

const char *games_browse_crumb(void) {
    return games_sysgrid_shown() ? "Shelf" : on_pick() ? games_suggest_crumb() : ui_console() ? games_wall_tab_short(g_tab) : games_wall_label(tab_con());
}
