/* SPDX-License-Identifier: AGPL-3.0-only */
/* In-game shortcuts (games_hotkeys.h).
 * Rewind is games_rewind.c; here it only gets its frames. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_hotkeys.h"
#include "domains/games/games_ff.h"
#include "domains/games/games_rewind.h"
#include "domains/games/games_state.h"
#include "domains/games/games_turbo.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_duo.h"
#include "core/hold.h"
#include "core/prefs.h"


static Uint32 g_saved_at;              /* last quick save, 0 = none since the game moved on by a load or reset */
static int g_reset_wait;               /* the reset waits until the spot before it is on the card */
static Uint32 g_reset_bare;            /* the spot could not be kept: until then a new reset goes on without it */
#define SPOT_FRAMES 3600               /* about a minute of play */
static unsigned g_since_reset = SPOT_FRAMES;   /* frames played since the last reset (stops counting there) */
static int g_ff_held;                  /* fast forward by the shortcut */
static unsigned g_ff_rel;              /* hold_releases() at the press: fast forward lasts while held */

/* The hints beside a game with two screens go after a few uses, for good. */
static void duo_keep(void) {
    sys_prefs_t p = *prefs_get();
    if (!ra_duo_on() || ra_duo_seen() == p.duo_seen) return;
    p.duo_seen = ra_duo_seen();
    sys_hw_prefs_save(&p);
}
void games_hk_session_begin(void) { ra_duo_seen_set(prefs_get()->duo_seen); ra_duo_pointer_set(prefs_get()->duo_pen); }

/* Quit: fast forward ends, held or left on: the next game starts at normal speed (GM-7). */
void games_hk_session_end(void) { duo_keep(); g_reset_wait = 0; g_reset_bare = 0; g_saved_at = 0; g_since_reset = SPOT_FRAMES; g_ff_held = 0; games_ff_set_on(NULL, 0); games_ff_frame(0, 0); games_turbo_end(); games_rw_end(); }

/* The game went back to an earlier moment: the next quick save is a new one. */
void games_hk_rewound(void) { g_saved_at = 0; }

/* The shortcut's own key still down: pocket-inputd's virtual key (main_input.c
 * table: 29 fast forward) lasts while its d-pad pin is held, so
 * another button's release does not end it. No pad: any release ends it. */
#define HK_BTN_FFWD   29
static int still_down(int btn, unsigned rel_at) {
    int d = hold_pad_button(btn);
    return d >= 0 ? d : hold_releases() == rel_at;
}

int games_hk_frame(int playing) {
    if (!playing) g_ff_held = 0;
    else ra_duo_pointer_set(prefs_get()->duo_pen);   /* changed in Settings meanwhile */
    if (g_ff_held && !still_down(HK_BTN_FFWD, g_ff_rel)) g_ff_held = 0;   /* right let go */
    games_ff_frame(g_ff_held, playing);   /* left on: goes on after a pause or a rewind */
    if (g_reset_wait) return 1;   /* the picture stands still until the spot is safe */
    if (!playing) return 0;
    if (g_since_reset < SPOT_FRAMES) ++g_since_reset;
    games_rw_frame();
    return 0;
}

/* ---- reset: the spot goes to "before reset" first ---- */

static void reset_now(app_ctx_t *ctx, const char *say) {
    g_reset_wait = 0; g_reset_bare = 0; g_saved_at = 0; g_since_reset = 0;
    retroarch_reset();
    games_turbo_end();
    shell_toast(ctx, say, 0);
}

static void not_kept(app_ctx_t *ctx, int full) {   /* nothing is lost yet; who wants it anyway resets again */
    g_reset_bare = (SDL_GetTicks() + 15000) | 1u;
    shell_toast(ctx, full ? "Card full \xC2\xB7 reset again to skip saving" : "Spot not saved \xC2\xB7 reset again to skip saving", 1);
}

int games_hk_reset_waiting(void) { return g_reset_wait; }

int games_hk_reset(app_ctx_t *ctx) {
    if (g_reset_wait) return 0;
    if (games_state_busy()) { shell_toast(ctx, "Still saving\xE2\x80\xA6", 0); return 0; }
    if (!retroarch_has_states() || (g_reset_bare && SDL_GetTicks() < g_reset_bare)) { reset_now(ctx, "Game reset"); return 1; }
    /* reset again within a minute: the spot worth keeping is the one already there */
    if (g_since_reset < SPOT_FRAMES && games_state_used(GST_RESET)) { reset_now(ctx, "Game reset \xC2\xB7 last spot kept"); return 1; }
    if (games_state_save(GST_RESET) != 0) { not_kept(ctx, 0); return 0; }
    g_reset_wait = 1;
    return 0;
}

int games_hk_state_event(app_ctx_t *ctx, const gst_event_t *ev) {
    if (ev->kind == GST_EV_LOADED && ev->ok) { g_saved_at = 0; g_since_reset = SPOT_FRAMES; }   /* a spot of its own again */
    if (ev->kind != GST_EV_SAVED || ev->slot != GST_RESET) return 0;
    if (!g_reset_wait) return 1;   /* the game was left meanwhile */
    g_reset_wait = 0;
    if (ev->ok) { reset_now(ctx, "Game reset \xC2\xB7 last spot kept"); return 2; }
    not_kept(ctx, ev->full);
    return 1;
}

/* Reset and load throw away play since the last save: the same combo pressed a
 * second time within ARM_MS does it (decision D4, 2026-12-13); save is instant
 * and always a new quick save, so it can't cost anything (2026-12-26). */
#define ARM_MS 2000u
static input_action_t g_arm;
static Uint32 g_arm_at;

static int armed(app_ctx_t *ctx, input_action_t act, const char *ask) {
    Uint32 now = SDL_GetTicks();
    if (g_arm == act && now - g_arm_at <= ARM_MS) { g_arm = ACT_NONE; return 1; }
    g_arm = act;
    g_arm_at = now;
    shell_toast(ctx, ask, 0);
    return 0;
}

void games_hk_action(app_ctx_t *ctx, input_action_t act) {
    int rc;
    if (g_reset_wait) return;
    if (act != ACT_GK_RESET && act != ACT_GK_LOAD) g_arm = ACT_NONE;   /* another shortcut disarms */
    switch (act) {
    case ACT_GK_RESET:
        if (armed(ctx, act, "Press again to reset")) games_hk_reset(ctx);
        break;
    case ACT_GK_SAVE:
        if (games_state_busy()) { shell_toast(ctx, "Still saving\xE2\x80\xA6", 0); break; }
        if (g_saved_at && SDL_GetTicks() - g_saved_at < ARM_MS) break;   /* a double press is one save */
        rc = games_state_save_quick();   /* success toasts from the worker */
        if (rc != 0) shell_toast(ctx, rc == -2 ? "This game can't save states" : "Save failed", 1);
        else g_saved_at = SDL_GetTicks() | 1u;
        break;
    case ACT_GK_LOAD:
        if (games_state_busy()) { shell_toast(ctx, "Still saving\xE2\x80\xA6", 0); break; }
        if (games_state_quicks() <= 0) { shell_toast(ctx, "No quick save yet", 0); g_arm = ACT_NONE; break; }
        if (!armed(ctx, act, "Press again to load the last quick save")) break;
        if (games_state_load(games_state_quick(0)) != 0) shell_toast(ctx, "Could not load that save state", 1);
        break;
    case ACT_GK_FFWD:
        if (games_ff_on()) { games_ff_set_on(ctx, 0); break; }   /* left on from the pause menu: this ends it */
        g_ff_held = 1;   /* hold: the mark shows while it lasts, no toast */
        g_ff_rel = hold_releases();
        break;
    default: break;
    }
}
