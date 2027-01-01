/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/games/games_pause.h"
#include "domains/games/games_pause_priv.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/games/achv.h"
#include "domains/games/achv_list.h"
#include "domains/games/games_cheats.h"
#include "domains/games/games_direct.h"
#include "domains/games/games_ff.h"
#include "domains/games/games_hotkeys.h"
#include "domains/games/cheat_store.h"
#include "domains/games/games_menu_sub.h"
#include "domains/games/games_reel.h"
#include "domains/games/games_slots.h"
#include "domains/games/games_state.h"
#include "domains/games/games_turbo.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_disk.h"
#include "domains/games/retroarch_fx.h"
#include "domains/media/media_session.h"
#include "core/draw.h"
#include "domains/games/games_ui.h"
#include "core/icons.h"
#include "core/prefs.h"
#include "core/sprite.h"

#include <stdio.h>
#include <string.h>

static gmenu_view_t g_view        = GMENU_MAIN;
static int          g_confirm_row = -1;
static int          g_disc_pick;   /* disc row: the disc Left / Right picked */
static char         g_title[128], g_cheat_val[40], g_core[40];
static int          g_cheat_acc, g_cheat_sig, g_cheat_dead;
static int          g_others;    /* another game was played: there is one to switch to */
static int          g_quick;     /* Switch game was opened from the game itself, not from the menu */
static int          g_pending;   /* slot stats + cheat match: after the first drawer frame (GM-15) */

const gp_state_t *gp_state(void) { static gp_state_t st; st.sel = gp_nav_sel(); st.confirm_row = g_confirm_row; st.disc_pick = g_disc_pick; return &st; }
int gp_row_on(int row) { return !(row == R_SWITCH && games_direct_on()) && (row >= R_PAGE2) == gp_nav_page() && (row != R_DISC || ra_disk_count() > 1) && (row != R_TURBO || games_turbo_key()) && (row != R_ACHV || achv_why() != ACHV_NO_SYSTEM); }
int gp_row_step(int row) { return row == R_DISC || row == R_FF || row == R_AUDIO; }

/* Which cheats are on, as one number: a resume toasts "3 cheats on" only when it changed. */
static int cheat_sig(void) {
    int s = 0;
    for (int i = 0; i < cheat_store_count(); ++i) if (cheat_store_get(i)->on) s = s * 31 + i + 1;
    return s;
}

static void cheat_value(void) {
    g_cheat_acc = cheat_store_value(g_cheat_val, sizeof(g_cheat_val));
    g_cheat_dead = !cheat_store_supported();
}

/* Rows that lead nowhere (GM-12): dim, no chevron; A says why (dead_why). */
int gp_row_dead(int row) {
    if (row == R_LOAD) return !g_pending && games_state_count() == 0;
    if (row == R_CHEATS) return g_cheat_dead;
    if (row == R_CORE) return retroarch_opt_count() <= 0;
    if (row == R_SWITCH) return !g_others;
    if (row == R_ACHV) return achv_why() != ACHV_COUNTS;
    return 0;
}
static const char *dead_why(int row) {
    return row == R_ACHV ? achv_why_say() : row == R_SWITCH ? "No other game to switch to" : row == R_LOAD ? "Nothing saved yet" : row == R_CHEATS ? "This emulator can't use cheats" : "This emulator has no options to change";
}
int gp_pending(void) { return g_pending; }
const char *gp_cheats_value(int *accent) { *accent = g_cheat_acc; return g_cheat_val; }
const char *gp_core_name(void) { return g_core; }

void games_pause_reset_cursor(void) {
    g_view = GMENU_MAIN;
    gp_nav_reset();
    g_others = games_reel_switch_any();
    media_quick_close();
    g_confirm_row = -1;
    g_disc_pick = ra_disk_index();
    games_slots_close(); achv_list_close();
    g_pending = 2;           /* slot stats and the cheat match run once the first frame is up: 2 = first render, 1 = second */
    snprintf(g_cheat_val, sizeof(g_cheat_val), "\xE2\x80\xA6");
    g_cheat_acc = 0; g_cheat_dead = 0;
    gp_stage_dirty();
}

int games_pause_switch(int from_play) {
    if (!games_reel_switch_any()) return 0;
    if (from_play) games_pause_reset_cursor();
    g_confirm_row = -1; g_quick = from_play; g_view = GMENU_SWITCH;
    games_reel_switch_open(from_play);
    return 1;
}
int games_pause_switching(void) { return g_view == GMENU_SWITCH; }

/* The drawer's first frame is on screen: now the slow part (once per open). */
static void finish_open(void) {
    if (!g_pending) return;
    g_pending = 0;
    games_state_refresh();   /* slot stats once per menu open, never per frame */
    cheat_value();           /* first open per game: state file + match (cheat_store.c), cached after */
    g_cheat_sig = cheat_sig();
}

static int resume(app_ctx_t *ctx) {
    int on = cheat_store_on_count();
    if (!g_pending && on > 0 && cheat_sig() != g_cheat_sig) {
        char m[32];
        snprintf(m, sizeof(m), on == 1 ? "1 cheat on" : "%d cheats on", on);
        shell_toast(ctx, m, 0);
    }
    return 1;
}

int games_pause_on_action(app_ctx_t *ctx, input_action_t act) {
    if (g_view != GMENU_SWITCH) finish_open();   /* a press before the second frame: the values it acts on are needed now */
    if (g_view != GMENU_SWITCH && games_turbo_action(ctx, act)) return 0;
    if (act == ACT_QUICK && g_view != GMENU_CHEATS) {   /* MENU: back to the game from any sub-view (GM-13) */
        if (g_view == GMENU_STATES) games_slots_close();
        achv_list_close();
        media_quick_close();
        g_view = GMENU_MAIN; g_confirm_row = -1;
        return resume(ctx);
    }
    if (g_view == GMENU_CHEATS) {
        int res = games_cheats_on_action(ctx, act);
        if (res) { g_view = GMENU_MAIN; cheat_value(); }
        return res == 2 ? resume(ctx) : 0;
    }
    if (g_view == GMENU_STATES) {
        int res = games_slots_on_action(ctx, act);
        if (res) g_view = GMENU_MAIN;
        return res == 2 ? 1 : 0;
    }
    if (g_view == GMENU_SWITCH) {
        int res = games_reel_switch_action(act);
        if (res == REEL_BACK) { g_view = GMENU_MAIN; gp_stage_dirty(); if (g_quick) return resume(ctx); }
        return res == REEL_PICK ? GP_SWITCH : 0;
    }
    if (g_view == GMENU_MUSIC) {   /* the music buttons keep their job; the rest is the list's */
        if (act == ACT_SELECT) return GP_MUSIC_APP;   /* the full app on top; B there comes back to this list */
        if (!media_card_action(ctx, act) && media_quick_on_action(ctx, act)) g_view = GMENU_MAIN;
        return 0;
    }
    if (g_view == GMENU_ACHV) { achv_list_action(act); if (!achv_list_shown()) g_view = GMENU_MAIN; return 0; }
    if (g_view != GMENU_MAIN) {
        if (games_sub_on_action(ctx, g_view, act)) g_view = GMENU_MAIN;
        return 0;
    }
    if (act == ACT_BACK && g_confirm_row >= 0) { g_confirm_row = -1; return 0; }   /* B keeps the game (GM-24) */
    if (act == ACT_BACK && gp_nav_page()) { gp_nav_open(0); return 0; }
    if (act == ACT_BACK || act == ACT_QUICK) { g_confirm_row = -1; return resume(ctx); }
    int sel = gp_nav_sel();
    if (act == ACT_UP || act == ACT_DOWN || act == ACT_LEFT || act == ACT_RIGHT) {
        g_confirm_row = -1;
        if (gp_nav_move(act)) return 0;
    }
    /* Media from every row, one press each: X, L1 / R1, L2 / R2 (media_card.c); Y, or X
     * with nothing loaded, opens the music list in the drawer. */
    int m = media_card_action(ctx, act);
    if (m == 2 || act == ACT_SEC) {
        g_confirm_row = -1;
        media_quick_open();
        if (media_quick_active()) g_view = GMENU_MUSIC;
        return 0;
    }
    if (m) return 0;
    if (sel == R_DISC) {   /* Left / Right pick, A swaps (eject, pick, insert) and resumes */
        int n = ra_disk_count();
        if ((act == ACT_LEFT || act == ACT_RIGHT) && n > 1) g_disc_pick = (g_disc_pick + (act == ACT_RIGHT ? 1 : n - 1)) % n;
        if (act != ACT_CONFIRM) return 0;
        char t[40];
        if (g_disc_pick == ra_disk_index()) { snprintf(t, sizeof(t), "Disc %d is already in", g_disc_pick + 1); shell_toast(ctx, t, 0); return 0; }
        if (ra_disk_insert(g_disc_pick) != 0) { shell_toast(ctx, "Could not change disc", 1); g_disc_pick = ra_disk_index(); return 0; }
        snprintf(t, sizeof(t), "Disc %d is in", g_disc_pick + 1);
        shell_toast(ctx, t, 0);
        return resume(ctx);
    }
    if (sel == R_FF) {   /* Left / Right set the speed, A starts or stops it and goes back to the game */
        if (act == ACT_LEFT || act == ACT_RIGHT) games_ff_step(act == ACT_RIGHT ? 1 : -1);
        if (act != ACT_CONFIRM) return 0;
        games_ff_set_on(ctx, !games_ff_on());
        return resume(ctx);
    }
    if (sel == R_AUDIO) {   /* a stepper only: the audio mix sub-view is gone (D11) */
        if (act == ACT_LEFT || act == ACT_RIGHT) media_mixer_adjust(2, act == ACT_RIGHT ? +5 : -5);
        return 0;
    }
    if (act != ACT_CONFIRM) return 0;
    if (gp_row_dead(sel)) { shell_toast(ctx, dead_why(sel), 0); if (sel == R_ACHV) achv_retry(); return 0; }

    if (sel == R_RESUME) return resume(ctx);
    if (sel == R_SAVE || sel == R_LOAD) { g_view = GMENU_STATES; games_slots_open(sel == R_SAVE); return 0; }
    if (sel == R_SWITCH) { g_quick = 0; g_view = GMENU_SWITCH; games_reel_switch_open(0); return 0; }
    if (sel == R_OPTIONS) { gp_nav_open(1); return 0; }
    if (sel == R_DISPLAY) { g_view = GMENU_DISPLAY;   games_sub_reset(g_view); return 0; }
    if (sel == R_CHEATS)  { g_view = GMENU_CHEATS;    games_cheats_open(g_title, g_core); return 0; }
    if (sel == R_CORE)    { g_view = GMENU_CORE_OPTS; games_sub_reset(g_view); return 0; }
    if (sel == R_TURBO)   { g_view = GMENU_TURBO;     games_sub_reset(g_view); return 0; }
    if (sel == R_ACHV) { if (achv_list_open(achv_running_key(), g_title)) g_view = GMENU_ACHV; return 0; }
    if (sel == R_DONE) { game_overlay_toggle_done(ctx); return 0; }
    if (sel == R_RESET) {
        if (g_confirm_row != R_RESET) { g_confirm_row = R_RESET; return 0; }
        g_confirm_row = -1;
        return games_hk_reset(ctx);   /* 0: it waits for the card, game_overlay goes on when it is done */
    }
    if (g_confirm_row != R_QUIT) { g_confirm_row = R_QUIT; return 0; }
    g_confirm_row = -1;
    return 2;
}

/* Emulator shown in the drawer header: the core's proper name from its .so. */
void games_pause_set_core(const char *core_so) {
    static const char *const names[][2] = {
        {"mgba", "mGBA"}, {"gambatte", "Gambatte"}, {"snes9x", "Snes9x"}, {"nestopia", "Nestopia UE"},
        {"genesis_plus_gx", "Genesis Plus GX"}, {"picodrive", "PicoDrive"}, {"pcsx_rearmed", "PCSX ReARMed"},
        {"fbneo", "FinalBurn Neo"}, {"mame2003_plus", "MAME 2003-Plus"}, {"mednafen_pce_fast", "Beetle PCE Fast"},
        {"mednafen_ngp", "Beetle NeoPop"}, {"mednafen_wswan", "Beetle Cygne"}, {"stella2014", "Stella 2014"},
        {"prosystem", "ProSystem"}, {"handy", "Handy"},
        {"flycast", "Flycast"}, {"ppsspp", "PPSSPP"}, {"mupen64plus_next", "Mupen64Plus-Next"}, {"fake08", "FAKE-08"},
        {"yabasanshiro", "YabaSanshiro"},
    };
    char stem[40] = "";
    if (core_so) snprintf(stem, sizeof(stem), "%.39s", core_so);
    char *suf = strstr(stem, "_libretro");
    if (suf) *suf = '\0';
    snprintf(g_core, sizeof(g_core), "%s", stem);
    games_cheats_new_session();   /* called once per game launch */
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        if (strcmp(stem, names[i][0]) == 0) { snprintf(g_core, sizeof(g_core), "%s", names[i][1]); break; }
}

const char *games_pause_hint(void) {
    if (g_view == GMENU_CHEATS) return games_cheats_hint();
    if (g_view == GMENU_STATES) return games_slots_hint();
    if (g_view == GMENU_SWITCH) return games_reel_switch_hint();
    if (g_view == GMENU_ACHV) return achv_list_hint();
    if (g_view == GMENU_MUSIC) return media_quick_hint();
    if (g_view != GMENU_MAIN) return games_sub_hint(g_view);
    int sel = gp_nav_sel();   /* the media buttons are on the card (media_card.c), not repeated here */
    if (g_confirm_row == R_QUIT) return prefs_get()->game_resume ? "[A] Save and Quit  [B] Keep Playing" : "[A] Quit  [B] Keep Playing";
    if (g_confirm_row == R_RESET) return "[A] Reset  [B] Keep Playing";
    if (gp_nav_page()) return sel == R_AUDIO ? "[</>] Change  [B] Back" : sel == R_ACHV && achv_why() == ACHV_NO_NET ? "[A] Try Again  [B] Back" : gp_row_dead(sel) ? "[B] Back" :
                                sel == R_DONE ? (game_overlay_done() ? "[A] Mark as Not Finished  [B] Back" : "[A] Mark as Finished  [B] Back") : "[A] Open  [B] Back";
    switch (sel) {
    case R_RESUME: return "[A] Resume";
    case R_DISC:   return "[</>] Pick Disc  [A] Change Disc  [B] Resume";
    case R_FF:     return games_ff_on() ? "[</>] Speed  [A] Stop  [B] Resume" : "[</>] Speed  [A] Start  [B] Resume";
    case R_QUIT:   return "[A] Quit  [B] Resume";
    case R_RESET:  return "[A] Reset  [B] Resume";
    default:       return gp_row_dead(sel) ? "[B] Resume" : "[A] Open  [B] Resume";
    }
}

/* Partial frames (shell_partial.c): what the last main view frame showed. A
 * press then repaints the drawer (the focus lives only there), the media card
 * when what it shows changed (the position bar: once a second while a song plays), the clock and battery likewise,
 * and the hint bar when its text did; not the stage. Anything else is a full frame: a sub-view, the
 * first frames of an open, a stage re-bake, a theme or look change; overlays,
 * toasts and other screens the shell rules out itself. */
static struct { int valid, con; unsigned music, status; const theme_t *th; Uint32 ms; char hint[160]; } g_shown;

int games_pause_damage(app_ctx_t *ctx, SDL_Rect *out) {
    if (!g_shown.valid || g_view != GMENU_MAIN || (ui_dots() && gp_nav_page()) || g_pending || !game_overlay_running() || game_overlay_playing() ||
        g_shown.th != app_theme(ctx) || g_shown.con != ui_m()->console || !gp_stage_ok(ctx) || SDL_GetTicks() - g_shown.ms > 2000)
        return 0;
    int n = 0;
    out[n++] = gp_drawer_rect();
    if (media_card_sig() != g_shown.music) out[n++] = gp_card_rect();
    if (gp_status_sig() != g_shown.status) out[n++] = gp_status_rect();
    if (strcmp(games_pause_hint(), g_shown.hint) != 0 && !(ui_dots() && gp_status_sig() != g_shown.status)) out[n++] = (SDL_Rect){0, SCREEN_H - HINTBAR_H, SCREEN_W, HINTBAR_H};
    return n;
}

static void shown_note(app_ctx_t *ctx) {
    g_shown.valid = g_view == GMENU_MAIN && gp_stage_ok(ctx) && !(ui_dots() && gp_nav_page());
    g_shown.con = ui_m()->console; g_shown.th = app_theme(ctx); g_shown.ms = SDL_GetTicks();
    g_shown.music = media_card_sig();
    g_shown.status = gp_status_sig();
    snprintf(g_shown.hint, sizeof(g_shown.hint), "%s", games_pause_hint());
}

/* The new look: the menu and its preview, or a page of its own. */
static void render_dots(app_ctx_t *ctx, SDL_Renderer *r, const char *con_tag, const char *game_title) {
    if (g_view == GMENU_MUSIC && !media_quick_active()) g_view = GMENU_MAIN;
    int page = g_view == GMENU_MAIN ? gp_nav_page() : g_view != GMENU_MUSIC && g_view != GMENU_DISPLAY;
    if (page) draw_rect(r, 0, 0, SCREEN_W, SCREEN_H - HINTBAR_H, app_theme(ctx)->bg);
    else gp_frame(ctx, r, g_view == GMENU_DISPLAY);
    if (g_view == GMENU_MAIN) gp_dots_list(ctx, r, con_tag, game_title);
    else if (g_view == GMENU_STATES) games_slots_render(ctx, r, NULL, 0);
    else if (g_view != GMENU_MUSIC) games_sub_render(ctx, r, g_view, con_tag, app_theme(ctx)->bg, NULL, 0);
    else {
        draw_rect(r, 0, 0, gp_drawer_rect().w, SCREEN_H - HINTBAR_H, app_theme(ctx)->bg);
        media_quick_render(ctx, r, (SDL_Rect){12, 16, 430, SCREEN_H - HINTBAR_H - 24});
    }
    if (!page) gp_card_draw(ctx, r, g_view == GMENU_MUSIC);
    gp_dots_hints(ctx, r, games_pause_hint());
    shown_note(ctx);
    if (g_pending > 1) { --g_pending; motion_poke(); }
}

void games_pause_render(app_ctx_t *ctx, SDL_Renderer *r,
                        const char *con_tag, SDL_Color brand, const char *game_title) {
    const theme_t *th = app_theme(ctx);
    char help[200] = "";
    snprintf(g_title, sizeof(g_title), "%s", game_title ? game_title : "");
    if (g_pending == 1) finish_open();   /* the first frame has been presented: the slow part, then this frame shows it */
    g_shown.valid = 0;
    if (g_view == GMENU_CHEATS) { games_cheats_render(ctx, r); return; }   /* full screen, own bands */
    if (g_view == GMENU_SWITCH) { games_reel_switch_render(ctx, r); return; }   /* the same */
    if (g_view == GMENU_ACHV) { achv_list_render(ctx, r, 1); return; }
    if (ui_dots()) { render_dots(ctx, r, con_tag, game_title); return; }
    gp_frame(ctx, r, g_view == GMENU_DISPLAY);
    if (g_view == GMENU_MUSIC && !media_quick_active()) g_view = GMENU_MAIN;   /* the Control Center's list took it over */
    if (g_view == GMENU_MAIN) {
        gp_main_list(ctx, r, con_tag, game_title);
        gp_card_draw(ctx, r, 0);
    } else if (g_view == GMENU_MUSIC) {   /* the list in the drawer, the card stays where it was */
        gp_lay_t L = gp_lay();
        int y0 = L.console ? 26 : 20;
        media_quick_render(ctx, r, (SDL_Rect){L.x, y0, L.w, L.bot - y0});
        gp_card_draw(ctx, r, 1);
    }
    else if (g_view == GMENU_STATES) games_slots_render(ctx, r, help, sizeof(help));
    else                             games_sub_render(ctx, r, g_view, con_tag, brand, help, sizeof(help));
    if (g_view != GMENU_MAIN && g_view != GMENU_MUSIC) gp_help(ctx, r, help);
    draw_rect(r, 0, SCREEN_H - HINTBAR_H, SCREEN_W, HINTBAR_H, th->bg);
    shell_draw_hints(ctx, r, 32, HINTS_Y, SCREEN_W - 32, games_pause_hint());
    shown_note(ctx);
    if (g_pending > 1) { --g_pending; motion_poke(); }   /* the next frame fills in the values */
}
