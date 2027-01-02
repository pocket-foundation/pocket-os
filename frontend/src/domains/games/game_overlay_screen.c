/* SPDX-License-Identifier: AGPL-3.0-only */
/* The games screen: starts, runs, pauses and quits a game. While none runs,
 * games_browse.c has the buttons and the picture. */
#include "domains/games/achv.h"
#include "domains/games/game_overlay_priv.h"
#include "domains/games/games_bios.h"
#include "domains/games/games_direct.h"
#include "domains/games/games_big.h"
#include "domains/games/games_browse.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_fx_sys.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_ff.h"
#include "domains/games/games_home.h"
#include "domains/games/games_hotkeys.h"
#include "domains/games/games_turbo.h"
#include "domains/games/games_library.h"
#include "domains/games/games_open.h"
#include "domains/games/games_pause.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_prompt.h"
#include "domains/games/games_reel.h"
#include "domains/games/games_rewind.h"
#include "domains/games/games_art.h"
#include "domains/games/covers_app.h"
#include "domains/games/games_saves.h"
#include "domains/games/saves_app.h"
#include "domains/games/games_state.h"
#include "domains/games/games_time.h"
#include "domains/games/games_index.h"
#include "domains/games/games_dash.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_shot.h"
#include "domains/games/games_suggest.h"
#include "domains/games/games_direct.h"
#include "domains/games/cheat_store.h"
#include "domains/games/games_wall.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_fx.h"
#include "core/draw.h"
#include "core/launcher.h"
#include "core/ui.h"
#include "core/open_request.h"
#include "core/recents.h"
#include "core/rescan.h"
#include "core/prefs.h"
#include "domains/media/media_session.h"

#include <stdio.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <string.h>

game_overlay_t GO = {.at = -1, .ask_at = -1, .pending = {-1, -1}, .run = {-1, -1}};
static int           g_con_sel = 0;             /* console of the running game */
static char          g_play_title[128] = "";
static int           g_rescan_due = 0;          /* a cover run finished while a game was loaded */
static int           g_away = 0;                /* paused game under the music app (drawer › music player) */

void game_overlay_shutdown(void) {
    games_shot_renderer(NULL);
    games_time_shutdown(); games_index_shutdown(); games_art_shutdown(); games_state_wait(); games_state_unbind(); games_prompt_close();
    retroarch_stop(); games_leave_free(); games_open_free(); games_reel_shutdown(); games_home_shutdown(); games_big_shutdown(); games_suggest_shutdown(); games_wall_shutdown(); games_pause_release();
}

void game_overlay_begin(app_ctx_t *ctx) { games_cover_cancel(); GO.state = STATE_PLAYING; games_pause_reset_cursor(); games_pause_release(); shell_set_fullscreen(ctx, 1); }

/* Save-state worker results (UI thread). */
static void poll_states(app_ctx_t *ctx) {
    gst_event_t ev;
    if (!games_state_poll(&ev)) return;
    if (GO.spot == SPOT_SAVING && ev.kind == GST_EV_SAVED && ev.slot == GST_AUTO) {   /* switching: game_overlay_opened() goes on */
        GO.spot = ev.ok ? SPOT_SAVED : SPOT_FAILED;
        if (ev.ok) { games_saves_invalidate(); games_time_save(); return; }
    }
    char m[64];
    int resume = ev.kind == GST_EV_LOADED && GO.state == STATE_RESUME, reset = games_hk_state_event(ctx, &ev);
    if (reset) {
        games_saves_invalidate();
        if (reset == 2 && GO.state == STATE_PAUSE && !g_away) game_overlay_begin(ctx);
        return;
    }
    if (!ev.ok || ev.slot != GST_AUTO || (ev.kind == GST_EV_LOADED && !resume)) {   /* the spot kept, and carrying on there, is what one expects: nothing to say */
        games_state_event_text(&ev, m, sizeof(m));
        shell_toast(ctx, m, !ev.ok);
    }
    if (ev.kind == GST_EV_SAVED) { games_saves_invalidate(); games_time_save(); return; }
    if (resume && !ev.ok) games_state_fresh();   /* that save is kept apart, not written over on quit */
    if (resume) games_prompt_close();
    if ((ev.ok || resume) && ((GO.state == STATE_PAUSE && !g_away) || resume)) game_overlay_begin(ctx);
}

/* Main-loop tick (every frame, any screen): save-state results, game art glue
 * (play hold, covers pop in, rescan after a run). 1 while saves are written. */
int game_overlay_bg_tick(app_ctx_t *ctx) {
    game_overlay_opened(ctx);
    if (GO.state != STATE_LIBRARY || shell_current(ctx) != DOMAIN_GAMES) games_big_tick();
    games_suggest_tick(ctx, GO.state == STATE_LIBRARY && shell_current(ctx) == DOMAIN_GAMES && games_browse_cards() && !games_open_active());
    if (!games_open_active() && GO.state != STATE_PAUSE && !(GO.state == STATE_LIBRARY && games_browse_full() && shell_current(ctx) == DOMAIN_GAMES)) games_reel_tick();
    poll_states(ctx);
    if (GO.sram_at && (GO.state == STATE_LIBRARY || (Sint32)(SDL_GetTicks() - GO.sram_at) >= 0)) { GO.sram_at = 0; retroarch_save_sram(); }
    if (GO.state == STATE_CLOSES && games_leave_due()) game_overlay_quit(ctx);
    if (games_leave_active() && GO.state == STATE_LIBRARY && shell_current(ctx) != DOMAIN_GAMES) games_leave_free();
    if (GO.state == STATE_PLAYING && !g_away) cheat_store_played();
    games_time_tick(GO.state == STATE_PLAYING && !g_away); achv_tick(GO.state == STATE_PLAYING && !g_away);
    retroarch_audio_hold(GO.state != STATE_PLAYING || games_open_active());   /* its sound starts when it stands alone; paused: no silence streamed to ALSA */
    if (games_art_bg(GO.state != STATE_LIBRARY)) {   /* new names / art in gamelist.xml */
        g_rescan_due = 1;   /* done on the next wall frame */
    }
    return games_state_busy();
}

/* Search / recent activity hand-off (core/open_request.h): focus that ROM on its system tab and launch it. */
static void take_open_request(app_ctx_t *ctx) {
    char path[1024];
    if (!open_request_take(DOMAIN_GAMES, path, sizeof(path), NULL, 0) || !path[0]) return;
    if (GO.state != STATE_LIBRARY) { shell_toast(ctx, "Quit the running game first", 1); return; }
    if (!strcmp(path, OPEN_GAMES_RECENTS)) { games_browse_recents(); return; }
    wall_ref_t ref;
    if (games_browse_focus(path, &ref)) game_overlay_launch(ctx, &ref, 0);   /* quitting lands on that system's wall */
    else shell_toast(ctx, "That game isn't in the library", 1);
}

int game_overlay_open_at(app_ctx_t *ctx, const char *path, int slot) {
    if (GO.state != STATE_LIBRARY) { shell_toast(ctx, "Quit the running game first", 1); return -1; }
    if (games_state_busy()) { shell_toast(ctx, "Still saving your last game\xE2\x80\xA6", 0); return -1; }
    GO.ask_at = slot;
    open_request_set(DOMAIN_GAMES, path, NULL);
    shell_push(ctx, DOMAIN_GAMES);
    return 0;
}

static void on_enter(app_ctx_t *ctx, domain_id_t from) {
    g_away = 0;
    /* HOME left a game loaded and paused: it comes back as it was (no rescan under a loaded core). */
    if (GO.state != STATE_LIBRARY) { shell_set_fullscreen(ctx, GO.state != STATE_RESUME); take_open_request(ctx); return; }
    if (games_direct_start(ctx)) return;   /* PortMaster retroarch shim: one core, then exit */
    games_browse_enter(from != DOMAIN_COVERS && from != DOMAIN_FILES, from == DOMAIN_HOME);
    int con = 0, sel = 0;                          /* back from a port: restore tab + cursor */
    if (games_ports_take_resume(ctx, &con, &sel)) games_browse_show(con, sel);
    take_open_request(ctx);
    GO.ask_at = -1;   /* that game was not found */
}

static char g_rel[384];   /* the running game inside its system folder */
const game_done_t *game_overlay_done(void) { return games_done_of(games_lib_console(g_con_sel)->folder, g_rel); }
void game_overlay_toggle_done(app_ctx_t *ctx) { games_time_save(); games_done_toggle(ctx, games_lib_console(g_con_sel)->folder, g_rel); }

void game_overlay_load(app_ctx_t *ctx, const wall_ref_t *ref) {
    GO.pending = *ref;
    const game_console_t *c = games_lib_console(ref->con);
    const game_rom_t *rom = &games_lib_roms(ref->con, NULL)[ref->idx];
    const char *rel = games_lib_rel(rom);
    snprintf(g_rel, sizeof(g_rel), "%s", rel ? rel : "");
    if (game_overlay_play(ctx, ref->con, c->core_so, rom->path, rom->title) == 0) { games_turbo_game(c->folder, g_rel); games_time_begin(rom); recents_add(REC_GAME, rom->title, c->full_name, rom->path); games_browse_played(); GO.run = GO.pending; }
}

void game_overlay_start_fresh(app_ctx_t *ctx) {
    games_state_fresh(); shell_toast(ctx, "Started fresh. Your last spot is in load state", 0); game_overlay_begin(ctx);
}

/* Start `core` on `path` ("" = no content) as a game of console `con`; 0 when it runs. */
int game_overlay_play(app_ctx_t *ctx, int con, const char *core, const char *path, const char *title) {
    const game_console_t *c = games_lib_console(con); char err[128] = "";
    if (retroarch_start(core, c->tag, c->folder, path, err, sizeof(err)) != 0) { shell_toast(ctx, err[0] ? err : "Could not load core", 1); return -1; }
    games_hk_session_begin(); games_rw_begin(c->folder); games_state_bind(c->folder); games_fx_sys_load(c->folder);   /* the system's picture and shape (D10) */
    const char *cm = cheat_store_take_start_msg();   /* "2 cheats on from last time" (start=1 only) */
    if (cm) shell_toast(ctx, cm, 0);
    game_overlay_music_started();
    media_mixer_music_follow();   /* §6.7.1: every game session starts at "follow master" */
    games_pause_set_core(core);
    snprintf(g_play_title, sizeof(g_play_title), "%.127s", title);
    g_con_sel = con;
    int rm = prefs_get()->game_resume;   /* 0 off, 1 quick resume (straight back in), 2 ask first */
    if (GO.at >= 0 && games_state_used(GO.at)) {
        if (GO.at != GST_AUTO) games_state_fresh();   /* the auto save is kept apart, not written over on quit */
        if (GO.at == GST_CHEATS) { cheat_store_all_off(); retroarch_apply_cheats(); }
        GO.state = STATE_RESUME;
        if (games_state_load(GO.at) == 0) return 0;
        GO.state = STATE_LIBRARY;
    }
    if (rm && games_state_used(GST_AUTO)) {
        if (GO.fresh) { game_overlay_start_fresh(ctx); return 0; }
        GO.state = STATE_RESUME;
        if (rm == 2) { games_prompt_resume(); return 0; }
        if (games_state_load(GST_AUTO) == 0) return 0;   /* poll_states() starts play when it lands */
    }
    game_overlay_begin(ctx);
    return 0;
}

/* Drawer › music player: the music app over the paused game (core loaded, not
 * ticked: its audio stays paused). Now Playing if a song is loaded (B: library,
 * as from Home), else the library; B there pops back here (on_return). */
static void open_music_app(app_ctx_t *ctx) {
    int loaded = media_session_status()->title[0] && !media_session_now_stopped();
    media_session_set_tab(MEDIA_TAB_MUSIC);
    media_session_set_browse(!loaded);
    media_session_set_from_browse(loaded); g_away = 1;
    shell_push(ctx, DOMAIN_MEDIA);
}

/* Back from the music app: the drawer, as it was left (its music list). */
static void on_return(app_ctx_t *ctx, domain_id_t from) {
    g_away = 0; games_browse_back(from);
    if (GO.state != STATE_LIBRARY) shell_set_fullscreen(ctx, GO.state != STATE_RESUME);
}

void game_overlay_unload(app_ctx_t *ctx, int save) {   /* back to the library; save 0: "continue?" cancelled, nothing ran */
    if (!game_overlay_running()) return;
    if (save && GO.state != STATE_RESUME && prefs_get()->game_resume) games_state_save(GST_AUTO);   /* serialised now, written in the background */
    games_time_end(); games_hk_session_end(); media_quick_close();
    games_state_unbind();
    retroarch_stop(); games_pause_release(); shell_set_fullscreen(ctx, 0); GO.state = STATE_LIBRARY; GO.run.con = -1; games_saves_invalidate();
#ifdef __GLIBC__
    malloc_trim(0);   /* a big core leaves up to 100 MB of freed heap with the UI */
#endif
    media_mixer_music_follow();   /* the music channel never leaks out of the game */
    games_direct_quit();
}
void game_overlay_quit(app_ctx_t *ctx) {
    if (GO.state != STATE_CLOSES) { games_leave_free(); games_open_free(); }
    game_overlay_unload(ctx, 1);
}

/* The user leaves the game: it goes back behind its cover, then it is closed (game_overlay_bg_tick). */
static void leave(app_ctx_t *ctx) {
    SDL_Rect card = games_reel_place();
    if (games_direct_on() || GO.run.con < 0 || !games_leave_start(games_wall_rom(&GO.run), games_browse_full() && prefs_get()->game_resume && retroarch_has_states() ? &card : NULL)) { game_overlay_quit(ctx); return; }
    if (GO.state == STATE_REWIND) games_rw_close();
    if (games_browse_full()) games_reel_enter(0, REEL_STILL);   /* the game left is the one played last */
    GO.state = STATE_CLOSES;
    shell_set_fullscreen(ctx, 1);
}
/* The library's first frame after a game: kept for the way back, before anyone sees it. */
void game_overlay_page(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!games_leave_active() || GO.state != STATE_LIBRARY || shell_current(ctx) != DOMAIN_GAMES) return;
    if (games_leave_due()) { games_leave_page(ctx, r); shell_set_fullscreen(ctx, games_leave_backs() || games_browse_full()); }
}

static void on_action(app_ctx_t *ctx, input_action_t act) {
    if (game_overlay_opening() || games_leave_active()) return;
    if (GO.state == STATE_LIBRARY) {
        if (!games_prompt_open()) games_browse_action(ctx, act);
        else if (games_prompt_on_action(act) == PR_LAUNCH) game_overlay_start_core(ctx, &GO.pending);
        return;
    }
    if (GO.state == STATE_RESUME) {
        int pr = games_prompt_on_action(act);
        if (GO.pending.con < 0 && pr == PR_CONTINUE && games_state_load(GST_AUTO) != 0) pr = PR_FRESH;   /* not from the library: no cover */
        if (GO.pending.con < 0) { if (pr == PR_FRESH) { games_prompt_close(); game_overlay_start_fresh(ctx); } }
        else if (pr == PR_CONTINUE || pr == PR_FRESH) { games_prompt_close(); game_overlay_open_then(ctx, &GO.pending, pr == PR_FRESH ? THEN_FRESH : THEN_CONTINUE); }
        if (pr == PR_CANCEL) { games_prompt_close(); game_overlay_unload(ctx, 0); }   /* B: back to the wall (D5) */
        return;
    }
    if (games_hk_reset_waiting() && act != ACT_GK_QUIT) return;   /* a moment: the spot is being saved */
    if (GO.state == STATE_PLAYING) {
        const Uint8 *k = SDL_GetKeyboardState(NULL);
        if (act == ACT_QUICK || act == ACT_GK_PAUSE || (act == ACT_BACK && k && k[SDL_SCANCODE_ESCAPE])) {
            GO.state = STATE_PAUSE; games_pause_reset_cursor(); retroarch_save_sram();
        } else if (act == ACT_GK_REWIND) { if (games_rw_open(ctx)) GO.state = STATE_REWIND; }
        else if (act >= ACT_GK_RESET && act <= ACT_GK_FFWD) games_hk_action(ctx, act);   /* in-game shortcuts */
        if (act != ACT_GK_QUIT) return;
    }
    if (GO.state == STATE_REWIND) {
        if (act == ACT_QUICK || act == ACT_GK_PAUSE) { games_rw_close(); GO.state = STATE_PAUSE; games_pause_reset_cursor(); return; }
        if (act != ACT_GK_QUIT) { if (games_rw_action(ctx, act) != RWS_STAY) game_overlay_begin(ctx); return; }
    }
    int res = act == ACT_GK_QUIT ? GP_QUIT : games_pause_on_action(ctx, act);   /* modifier + start: quit, auto save */
    if (res == GP_RESUME) { GO.state = STATE_PLAYING; games_pause_release(); shell_set_fullscreen(ctx, 1); }
    else if (res == GP_QUIT) leave(ctx);
    else if (res == GP_MUSIC_APP) open_music_app(ctx);
    else if (res == GP_SWITCH) game_overlay_switch(ctx);
}

static void render_playing(app_ctx_t *ctx, SDL_Renderer *r) {
    games_shot_renderer(r); game_overlay_direct_ready(ctx, r);
    if (GO.state != STATE_PLAYING && games_open_active()) games_open_free();   /* the menu came up while the game faded in */
    int moved = games_hk_frame(GO.state == STATE_PLAYING);   /* fast forward end, a moment for rewind (games_hotkeys.c) */
    retroarch_tick(GO.state != STATE_PLAYING || moved || games_open_fades());
    games_turbo_frame(ctx, GO.state == STATE_PLAYING);
    if (retroarch_gave_up()) { games_open_free(); game_overlay_unload(ctx, 0); shell_toast(ctx, "This game could not start", 1); return; }
    if (GO.state == STATE_PLAYING) {            /* paused: the drawer paints its own stage + preview */
        draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, (SDL_Color){0, 0, 0, 255});
        retroarch_render(r, 0, 0, SCREEN_W, SCREEN_H);
        game_overlay_mark(ctx, r);
        if (games_open_active()) games_open_over(ctx, r, games_open_fades() || games_shot_lit());
    }
    if (GO.state == STATE_REWIND) games_rw_render(ctx, r);
    if (GO.state == STATE_PAUSE) {
        const game_console_t *c = games_lib_console(g_con_sel);
        games_pause_render(ctx, r, c->tag, c->brand, g_play_title);
    }
}

static const char *hint_text(const app_ctx_t *ctx);
static void render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (GO.state == STATE_LIBRARY) shell_set_fullscreen(ctx, game_overlay_opening() || games_leave_backs() || games_browse_full());
    if (game_overlay_opening()) games_open_render(ctx, r);
    else if (GO.state == STATE_CLOSES) games_leave_render(ctx, r);
    else if (GO.state == STATE_LIBRARY && games_leave_backs()) { if (games_leave_back(ctx, r)) shell_set_fullscreen(ctx, games_browse_full()); }
    else if (GO.state == STATE_LIBRARY || GO.state == STATE_RESUME) {
        if (g_rescan_due && GO.state == STATE_LIBRARY && games_prompt_open() != PROMPT_BIOS) { g_rescan_due = 0; games_browse_rescan(); }
        games_browse_render(ctx, r, games_prompt_open() != PROMPT_NONE);
        games_prompt_render(ctx, r);
        if (GO.state == STATE_LIBRARY && games_browse_full() && (games_prompt_open() || games_browse_modal())) {   /* the shell draws no bar there */
            draw_rect(r, 0, SCREEN_H - HINTBAR_H, SCREEN_W, HINTBAR_H, games_reel_ground());
            shell_draw_hints(ctx, r, ui_dots() ? 16 : 32, HINTS_Y, SCREEN_W - 32, hint_text(ctx));
        }
    }
    else                          render_playing(ctx, r);
}

static int games_modal_open(const app_ctx_t *ctx) {
    (void)ctx; return GO.state != STATE_LIBRARY || games_open_active() || games_leave_active() || games_prompt_open() || games_browse_modal();
}

static const char *hint_text(const app_ctx_t *ctx) {
    if (games_prompt_open()) return games_prompt_hint();
    return GO.state != STATE_LIBRARY ? games_pause_hint() : games_browse_hint(ctx);
}

static const char *games_breadcrumb(const app_ctx_t *ctx) {
    (void)ctx; static char b[48];
    if (GO.state == STATE_LIBRARY && games_browse_alone()) return "Recents";
    snprintf(b, sizeof(b), "Games / %s", games_browse_crumb());
    return b;
}

static const char *games_hint_meta(const app_ctx_t *ctx) {
    return GO.state != STATE_LIBRARY || games_prompt_open() ? NULL : games_browse_meta(ctx);
}

static int damage(app_ctx_t *ctx, SDL_Rect *out) {
    if (GO.state == STATE_LIBRARY && !games_modal_open(ctx)) return games_browse_damage(out);
    return GO.state == STATE_REWIND || games_leave_active() || game_overlay_opening() ? 0 : games_pause_damage(ctx, out);
}

static int own_select(const app_ctx_t *ctx) { (void)ctx; return GO.state == STATE_LIBRARY && games_browse_cards(); }

static int bare(const app_ctx_t *ctx) { (void)ctx; return ui_dots(); }

static const screen_vtable_t g_vtable = {
    .id = DOMAIN_GAMES, .name = "Games", .on_enter = on_enter, .on_return = on_return, .on_action = on_action,
    .render = render, .hint_text = hint_text, .breadcrumb = games_breadcrumb, .modal_open = games_modal_open,
    .hint_meta = games_hint_meta, .damage = damage, .own_select = own_select, .bare = bare,   /* paused drawer: partial frames */
};

const screen_vtable_t *game_overlay_screen_vtable(void) { return &g_vtable; }

static int game_done(const recent_item_t *it) { return games_done_path(it->path, it->ts); }

/* The games wall and its game art hub (main.c registers both through this). */
void game_overlay_register(app_ctx_t *shell, void (*reg)(app_ctx_t *, const screen_vtable_t *)) {
    reg(shell, &g_vtable);
    reg(shell, covers_app_vtable());
    reg(shell, saves_app_vtable());
    recents_set_art(REC_GAME, games_cover_for_recent);
    recents_set_done(REC_GAME, game_done); games_home_register();
    recents_on_forget(games_time_clear);
    rescan_register(games_browse_rescan);   /* music › options › rescan */   /* home's continue card shows the cover */
}

int game_overlay_direct_ok(app_ctx_t *ctx) {   /* the OSD and toasts stay on the fast path (main_hud.c) */
    return GO.state == STATE_PLAYING && !g_away && !games_open_active() && !shell_overlay_modal(ctx) && !retroarch_gave_up();   /* render_playing() closes it */
}
int game_overlay_ref(wall_ref_t *out) { *out = GO.run; return GO.state != STATE_LIBRARY && GO.run.con >= 0; }
int game_overlay_running(void) { return GO.state != STATE_LIBRARY; }
int game_overlay_playing(void) { return GO.state == STATE_PLAYING; }

/* Screen timeout: the screen is going off, so open the pause drawer first. */
void game_overlay_pause(void) { if (GO.state == STATE_PLAYING) { GO.state = STATE_PAUSE; games_pause_reset_cursor(); retroarch_save_sram(); } }
