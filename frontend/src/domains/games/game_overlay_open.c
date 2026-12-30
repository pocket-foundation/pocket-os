/* SPDX-License-Identifier: AGPL-3.0-only */
/* From A to a running game: what is asked first, the opening (games_open.h) and what follows it, and switching
 * from one game to another. */
#include "domains/games/game_overlay_priv.h"
#include "domains/games/games_bios.h"
#include "domains/games/games_browse.h"
#include "domains/games/games_direct.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_open.h"
#include "domains/games/games_pause.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_prompt.h"
#include "domains/games/games_reel.h"
#include "domains/games/games_rewind.h"
#include "domains/games/games_state.h"
#include "domains/games/retroarch.h"
#include "core/launcher.h"
#include "core/open_request.h"
#include "core/prefs.h"
#include "core/recents.h"
#include "domains/media/media_session.h"

#include <stdio.h>

/* settings > sound > music keeps playing in games, off: music pauses when a game starts. */
void game_overlay_music_started(void) {
    if (!prefs_get()->bg_music && media_session_status()->playing) media_session_cmd("HUSH");
}

void game_overlay_open_then(app_ctx_t *ctx, const wall_ref_t *ref, int then) {
    const game_rom_t *rom = games_wall_rom(ref);
    GO.pending = *ref; GO.then = then;
    games_open_start(ctx, rom);
    if (then != THEN_SWITCH && !(GO.state == STATE_LIBRARY && games_browse_full())) return;
    SDL_Rect at; int pic;
    SDL_Texture *t = games_reel_card(rom, &at, &pic);   /* from the reel: the picture grows into the game */
    if (t && pic && !GO.fresh && GO.at < 0 && games_will_continue(rom)) games_open_from(t, at);
    else if (t && !pic) games_open_from(NULL, at);
}
/* The cover is on its way, over the library or over the game that is left. */
int game_overlay_opening(void) { return games_open_active() && (GO.state == STATE_LIBRARY || GO.state == STATE_RESUME || (GO.state == STATE_PAUSE && GO.then == THEN_SWITCH)); }

static wall_ref_t g_port;
static void port_go(app_ctx_t *ctx) { game_overlay_launch(ctx, &g_port, 0); }

/* The cover first; a game that asks "continue?" loads for the question, its cover comes after the answer. */
void game_overlay_start_core(app_ctx_t *ctx, const wall_ref_t *ref) {
    if (prefs_get()->game_resume == 2 && !GO.fresh && GO.at < 0 && games_has_spot(games_wall_rom(ref))) game_overlay_load(ctx, ref);
    else game_overlay_open_then(ctx, ref, THEN_START);
}

void game_overlay_launch(app_ctx_t *ctx, const wall_ref_t *ref, int fresh) {
    games_reel_switch_fresh();
    if (games_open_active()) return;
    GO.fresh = fresh; GO.at = GO.ask_at; GO.ask_at = -1;   /* kept while the bios sheet asks */
    const game_rom_t *rom = &games_lib_roms(ref->con, NULL)[ref->idx];
    char err[128] = "";
    if (games_own_program(ref->con)) {
        if (ref != &g_port) g_port = *ref;
        if (shell_ask_backup(ctx, "Stop and start", port_go)) return;
        int con, sel;
        games_browse_cursor(&con, &sel);
        if (con == WALL_TAB_REC && !recents_paused()) sel = 0;   /* it is the newest one when the page is back */
        if (games_port_launch(rom->path, rom->title, con, sel, err, sizeof(err)) != 0)
            shell_toast(ctx, err[0] ? err : "Could not start port", 1);
        else { game_overlay_music_started(); launcher_hold(1); game_overlay_open_then(ctx, ref, THEN_PORT); }
        return;
    }
    if (!games_lib_core_ready(ref->con)) { shell_toast(ctx, "This system's emulator isn't installed", 1); return; }
    if (games_state_busy()) { shell_toast(ctx, "Still saving your last game\xE2\x80\xA6", 0); return; }
    char files[160];
    int hle = 0, bs = games_bios_launch(ref->con, rom->path, files, sizeof(files), &hle);
    if (bs != BIOS_OK) { GO.pending = *ref; games_prompt_bios(bs, files, hle, ref->con, rom->path); return; }
    game_overlay_start_core(ctx, ref);
}

/* Another game: this one goes (its spot is saved), then that one starts like from the library. */
static void switched(app_ctx_t *ctx) {
    char files[160]; int hle;
    const game_rom_t *rom = games_wall_rom(&GO.pending);
    GO.then = THEN_START; GO.spot = SPOT_NONE; GO.at = -1; GO.fresh = 0;
    game_overlay_unload(ctx, 0);
    shell_set_fullscreen(ctx, 1);
    int ready = !games_own_program(rom->con) && games_bios_launch(rom->con, rom->path, files, sizeof(files), &hle) == BIOS_OK;
    if (ready) game_overlay_load(ctx, &GO.pending);
    games_open_load_end();
    if (GO.state != STATE_LIBRARY) games_browse_follow(&GO.pending);   /* leaving it goes back to its own place */
    if (GO.state != STATE_LIBRARY && !games_prompt_open()) return;
    games_open_stop(ctx);
    if (!ready) game_overlay_launch(ctx, &GO.pending, 0);   /* a port, or its bios sheet */
}

void game_overlay_switch(app_ctx_t *ctx) {
    wall_ref_t ref;
    if (!games_reel_switch_ref(&ref)) { game_overlay_begin(ctx); return; }
    const char *why = games_block(games_wall_rom(&ref));
    if (why) { shell_toast(ctx, why, 1); return; }
    if (games_state_busy()) { shell_toast(ctx, "Still saving\xE2\x80\xA6", 0); return; }   /* a quick save just before */
    int saves = prefs_get()->game_resume && retroarch_has_states();
    GO.spot = saves && games_state_save(GST_AUTO) == 0 ? SPOT_SAVING : SPOT_NONE;
    if (GO.spot == SPOT_NONE && !games_reel_switch_sure()) { shell_toast(ctx, saves ? "Your spot could not be saved" : "Your spot will not be saved", 1); return; }
    GO.at = -1; GO.fresh = 0;
    game_overlay_open_then(ctx, &ref, THEN_SWITCH);
}

/* The cover stands on the screen: now what takes time. */
void game_overlay_opened(app_ctx_t *ctx) {
    if (!games_open_active()) return;
    if (shell_current(ctx) != DOMAIN_GAMES && GO.state != STATE_PLAYING) {   /* left meanwhile */
        launcher_hold(0); games_open_stop(ctx);
        if (GO.state == STATE_RESUME) game_overlay_unload(ctx, 0);
        return;
    }
    if (GO.then == THEN_SWITCH && GO.spot == SPOT_SAVING) return;   /* nothing is closed before its spot is on the card */
    if (GO.then == THEN_SWITCH && GO.spot == SPOT_FAILED) { GO.then = THEN_START; games_open_stop(ctx); shell_set_fullscreen(ctx, 1); return; }   /* the game is still here, the toast says why */
    if (!games_open_due()) return;
    if (GO.then == THEN_PORT) { launcher_hold(0); return; }   /* this frame stays until the port draws */
    games_open_load_begin();
    if (GO.then == THEN_SWITCH) { switched(ctx); return; }
    if (GO.then == THEN_START) game_overlay_load(ctx, &GO.pending);
    else if (GO.then == THEN_FRESH || games_state_load(GST_AUTO) != 0) game_overlay_start_fresh(ctx);
    games_open_load_end();
    if (GO.state == STATE_LIBRARY || games_prompt_open()) games_open_stop(ctx);   /* the toast says why; or it asks */
}

/* The side button (user decision 2026-12-27). */
int game_overlay_recents_key(app_ctx_t *ctx) {
    int here = shell_current(ctx) == DOMAIN_GAMES;
    if (GO.state == STATE_LIBRARY) {
        if (games_open_active() || games_leave_active()) return 0;   /* a game is on its way, or on its way out */
        if (here && games_browse_alone() && !games_prompt_open()) return 1;
        games_prompt_close();
        open_request_set(DOMAIN_GAMES, OPEN_GAMES_RECENTS, NULL);
        shell_goto(ctx, DOMAIN_GAMES);
        return 0;
    }
    if (!here) shell_goto(ctx, DOMAIN_GAMES);   /* the game waits behind another screen */
    if (GO.state == STATE_RESUME || GO.state == STATE_CLOSES || game_overlay_opening()) return 0;
    if (games_direct_on()) { game_overlay_pause(); return 0; }
    if (GO.state == STATE_REWIND) { games_rw_close(); game_overlay_begin(ctx); }
    if (GO.state == STATE_PAUSE && games_pause_switching()) {
        if (games_pause_on_action(ctx, ACT_BACK) == GP_RESUME) game_overlay_begin(ctx);
        return 0;
    }
    int play = GO.state == STATE_PLAYING;
    if (!games_pause_switch(play)) { shell_toast(ctx, "No other game to switch to", 0); return 0; }
    if (play) { GO.state = STATE_PAUSE; GO.sram_at = (SDL_GetTicks() + 500) | 1u; }   /* a slow card would hold the reel up */
    return 0;
}
