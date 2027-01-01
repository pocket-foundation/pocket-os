/* SPDX-License-Identifier: AGPL-3.0-only */
/* Lock screen and passcode (REQ §4.6, §5.10.1; docs/ux/03-system-flows-and-states.md
 * §3; drawing: lock_draw.c, lock_pad.c, lock_music.c).
 *
 * Phone-style. The power key turns the screen off and engages the lock
 * silently (shell_power.c); a press wakes on the lock screen. B unlocks (user
 * decision); with a passcode set (core/lock.h) B opens the code entry: 4 D-pad
 * presses, B back. A wrong code shakes and clears; 5 wrong tries = a 30 s
 * wait. While locked nothing reaches a screen: volume, brightness, the media
 * key and power pass (shell.c), and with media loaded A (or X) plays / pauses,
 * and with a song loaded L1 / R1 go to the previous / next song. Anything
 * else shows "press b to unlock". The side switch "lock buttons" blocks all of it (shell_keys.c); a
 * press that wakes the screen only wakes (main_idle.c). The lock screen goes
 * dark after 10 s without input; the lock stays.
 *
 * The same entry pad sets, changes and removes the passcode over Settings
 * (lock_pin_setup_request): no code yet = new + confirm; else the current
 * code first, then change or remove. The wallpaper editor (lock_wall.c) is
 * routed the same way: lock_setup_open / _action / _render. */
#include "shell/shell_priv.h"
#include "core/ui.h"
#include "core/dev_mode.h"
#include "core/idle.h"
#include "core/lock.h"
#include "core/moves.h"
#include "core/sys_hw.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/media/media_session.h"

#include <stdio.h>
#include <string.h>

#define DARK_MS     10000u
#define FLASH_MS    1800u
#define SHAKE_MS    420u
#define MAX_FAILS   5
#define COOLDOWN_MS 30000u

enum { LM_GUARD = 0, LM_CODE };

static int    g_locked, g_mode, g_setup, g_choose;   /* g_setup: LOCK_SU_*; g_choose: 0 change, 1 remove */
static char   g_code[LOCK_PIN_LEN], g_first[LOCK_PIN_LEN];
static int    g_n, g_fails, g_prev_idle = -1, g_after = -1;   /* g_after: setup step once the shake ends */
static Uint32 g_flash_until, g_last_ms, g_cool_until, g_shake_t0;
static char   g_flash[64];

static void flash(const char *msg) {
    snprintf(g_flash, sizeof(g_flash), "%s", msg);
    g_flash_until = SDL_GetTicks() + FLASH_MS;
}

/* Read by the drawing files. */
int         lock_mode_code(void)   { return g_mode == LM_CODE; }
int         lock_setup_step(void)  { return g_setup; }
int         lock_choose_sel(void)  { return g_choose; }
int         lock_entered(void)     { return g_n; }
const char *lock_flash(void)       { return (Sint32)(g_flash_until - SDL_GetTicks()) > 0 ? g_flash : NULL; }
int lock_cooldown_s(void) {
    Sint32 left = (Sint32)(g_cool_until - SDL_GetTicks());
    return left > 0 ? (int)((left + 999) / 1000) : 0;
}
static int shaking(void) { return g_shake_t0 && SDL_GetTicks() - g_shake_t0 < SHAKE_MS; }
int lock_shake_dx(void) {   /* damped sine, 4 swings */
    if (!shaking()) return 0;
    double t = (double)(SDL_GetTicks() - g_shake_t0) / SHAKE_MS;
    double s = t * 4.0 - (int)(t * 4.0);   /* phase of the current swing */
    double tri = s < 0.25 ? s * 4.0 : s < 0.75 ? 2.0 - s * 4.0 : s * 4.0 - 4.0;   /* -1..1 */
    return (int)(16.0 * (1.0 - t) * tri);
}
int lock_wrong(void) { return shaking(); }

/* The shake is over: clear the dots, move the setup flow on. */
static void settle(void) {
    if (!g_shake_t0 || shaking()) return;
    g_shake_t0 = 0;
    g_n = 0;
    if (g_after >= 0) { g_setup = g_after; g_after = -1; }
}

static void wrong(const char *msg, int counts) {
    g_shake_t0 = SDL_GetTicks();
    flash(msg);
    if (counts && ++g_fails >= MAX_FAILS) {
        g_fails = 0;
        g_cool_until = SDL_GetTicks() + COOLDOWN_MS;
        g_flash_until = 0;   /* the countdown says it */
    }
}

int lock_active(void)     { return g_locked; }
int lock_setup_open(void) { return g_setup != LOCK_SU_NONE || lock_wall_edit_open(); }   /* the wallpaper editor is an overlay too */

void lock_engage(app_ctx_t *ctx) {
    if (game_overlay_playing()) game_overlay_pause();   /* the direct game path would draw over the lock */
    ctx->notif_open = 0;
    lock_wall_edit_close();
    g_locked = 1;
    g_mode = LM_GUARD;
    g_setup = LOCK_SU_NONE;
    g_n = 0;
    g_shake_t0 = 0;
    g_after = -1;
    g_flash_until = 0;
    g_last_ms = SDL_GetTicks();
    lock_frame_reset();
    fprintf(stderr, "[PocketOS] locked\n");
}

static void unlock(void) {
    g_locked = 0;
    g_mode = LM_GUARD;
    g_n = 0;
    g_fails = 0;
    g_flash_until = 0;
    lock_wall_free();
    fprintf(stderr, "[PocketOS] unlocked\n");
}

const char *lock_hint(void) {
    if (g_locked && pmenu_open()) return pmenu_hint();   /* power dialog over the lock */
    if (g_setup == LOCK_SU_CHOOSE) return "[Left/Right] Choose  [A] Select  [B] Cancel";
    if (g_setup) return "[D-Pad] Enter passcode  [B] Cancel";
    if (g_mode == LM_CODE) return "[D-Pad] Enter passcode  [B] Back";
    return "[B] Unlock";
}

int lock_animating(void) { return shaking() || (g_shake_t0 && !shaking()) || lock_wall_edit_busy() || mv_digits_on(MV_D_LOCK_H) || mv_digits_on(MV_D_LOCK_M); }   /* until settle() ran */

/* A (X alias) / L1 / R1: media while locked (user decision: A = play / pause, B = unlock). 1 = handled. */
static int transport(input_action_t act) {
    /* only for what is loaded: with nothing on, A must never start a song by itself */
    if ((act == ACT_CONFIRM || act == ACT_CTX) && (lock_music_on() || media_session_video_active())) {
        media_session_toggle_active();
        return 1;
    }
    if ((act != ACT_L1 && act != ACT_R1) || !lock_music_on()) return 0;
    const char *msg = lock_music_step(act == ACT_R1 ? +1 : -1);
    if (msg) flash(msg);
    return 1;
}

/* One D-pad press into the code; 1 = all 4 are in (g_code). */
static int code_key(input_action_t act) {
    if (shaking() || lock_cooldown_s() > 0) return 0;
    char c = lock_pin_symbol(act);
    if (!c || g_n >= LOCK_PIN_LEN) return 0;
    g_code[g_n++] = c;
    return g_n == LOCK_PIN_LEN;
}

void lock_dispatch(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    g_last_ms = SDL_GetTicks();
    settle();
    if (transport(act)) return;
    if (g_mode == LM_GUARD) {
        if (act != ACT_BACK) { flash(ui_ab("Press B to unlock")); return; }
        if (!lock_pin_is_set()) { unlock(); return; }
        g_mode = LM_CODE;
        g_n = 0;
        g_flash_until = 0;
        return;
    }
    if (act == ACT_BACK) { g_mode = LM_GUARD; g_n = 0; g_shake_t0 = 0; g_flash_until = 0; return; }
    if (!code_key(act)) return;
    if (lock_pin_check(g_code)) unlock();
    else wrong("Wrong passcode", 1);
    memset(g_code, 0, sizeof(g_code));
}

static void setup_close(app_ctx_t *ctx, const char *msg) {
    g_setup = LOCK_SU_NONE;
    g_n = 0;
    g_after = -1;
    g_shake_t0 = 0;
    memset(g_first, 0, sizeof(g_first));
    memset(g_code, 0, sizeof(g_code));
    if (msg) shell_toast(ctx, msg, 0);
}

void lock_setup_action(app_ctx_t *ctx, input_action_t act) {
    if (lock_wall_edit_open()) { lock_wall_edit_action(ctx, act); return; }
    settle();
    if (act == ACT_BACK) { setup_close(ctx, lock_pin_is_set() ? "Passcode unchanged" : "No passcode set"); return; }
    if (g_setup == LOCK_SU_CHOOSE) {
        if (act == ACT_LEFT || act == ACT_RIGHT) g_choose = !g_choose;
        else if (act == ACT_CONFIRM && g_choose == 0) { g_setup = LOCK_SU_NEW; g_n = 0; }
        else if (act == ACT_CONFIRM) { lock_pin_clear(); setup_close(ctx, "Passcode removed"); }
        return;
    }
    if (!code_key(act)) return;
    if (g_setup == LOCK_SU_VERIFY) {
        if (lock_pin_check(g_code)) { g_setup = LOCK_SU_CHOOSE; g_choose = 0; g_n = 0; g_fails = 0; }
        else wrong("Wrong passcode", 1);
    } else if (g_setup == LOCK_SU_NEW) {
        memcpy(g_first, g_code, LOCK_PIN_LEN);
        g_setup = LOCK_SU_CONFIRM;
        g_n = 0;
    } else if (memcmp(g_first, g_code, LOCK_PIN_LEN) != 0) {
        wrong("Those did not match, start again", 0);
        g_after = LOCK_SU_NEW;
    } else {
        int had = lock_pin_is_set(), rc = lock_pin_set(g_code);
        setup_close(ctx, rc != 0 ? "Could not save the passcode" : had ? "Passcode changed" : "Passcode set");
    }
    memset(g_code, 0, sizeof(g_code));
}

void lock_frame(app_ctx_t *ctx) {
    lock_wall_edit_frame();
    if (lock_pin_setup_take() && !g_locked) {
        g_setup = lock_pin_is_set() ? LOCK_SU_VERIFY : LOCK_SU_NEW;
        g_n = 0; g_flash_until = 0; g_after = -1;
    }
    settle();
    int st = (int)idle_state();
    if (g_prev_idle == IDLE_OFF && st != IDLE_OFF) {   /* woke up: start on the lock screen, fresh timer */
        g_last_ms = SDL_GetTicks();
        if (g_locked) { g_mode = LM_GUARD; g_n = 0; g_flash_until = 0; lock_frame_reset(); }
    }
    g_prev_idle = st;
    if (sys_hw_power_key_blocked()) { g_last_ms = SDL_GetTicks(); lock_frame_reset(); }   /* just resumed from sleep */
    if (!g_locked) return;
    if (pmenu_open()) g_last_ms = SDL_GetTicks();   /* power dialog over the lock: stay lit */
    if (st == IDLE_ON && !dev_snapshot_active() && SDL_GetTicks() - g_last_ms > DARK_MS) {
        (void)ctx;
        idle_force_off();   /* back to dark quickly; the lock stays */
    }
}
