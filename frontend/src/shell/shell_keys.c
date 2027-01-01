/* SPDX-License-Identifier: AGPL-3.0-only */
/* HOME key and side switch (docs/ux/03-system-flows-and-states.md "Home button"
 * and "Side switch"; hardware: docs/brick-pro-hardware.md).
 *
 * HOME (raw SDL button 17, KEY_HOMEPAGE) only carries its press (ACT_HOME); the
 * release comes from core/hold.h like every hold gesture: released before
 * HOME_HOLD_MS = short press, still down at HOME_HOLD_MS = long press.
 *   short (prefs home_short): Recents, in a game Switch game, again: back (user
 *         decision 2026-12-27) / pause menu only / off / go home — in a running
 *         game the first press opens the pause menu, a second one goes Home with
 *         the game kept loaded and paused (Games brings it back).
 *   long (prefs home_long): app switcher (switcher.c) / control center /
 *         screenshot / off.
 * HOME steps aside (does nothing) while it is the hotkey modifier or a single-
 * press hotkey in hotkeys.conf, so those keep working exactly as configured.
 *
 * Side switch: core/side_switch.h gives on / off; prefs side_fn says what on
 * means. Applied at start, on each flip with a toast. The UI also starts anew
 * after each port, so a mute or unmute by hand (A on the Control Center's volume)
 * is kept in <run>/side-hand until the switch is moved or the handheld is off.
 * Starting muted by the switch is said once: no sound must not look broken. */
#define _POSIX_C_SOURCE 200809L
#include "shell/shell_priv.h"
#include "core/hold.h"
#include "core/leds.h"
#include "core/pad_test.h"
#include "core/port_levels.h"
#include "core/prefs.h"
#include "core/sfx.h"
#include "core/sprite.h"
#include "core/side_switch.h"
#include "core/sys_hw.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/media/media_session.h"
#include "domains/settings/settings_screen.h"

#include "shell/boot_handover.h"
#include "core/dev_mode.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define HOME_HOLD_MS 600u
#define LOCK_TOAST_MS 2500u

static int      g_armed;          /* HOME down, not resolved yet */
static Uint32   g_home_t0;
static unsigned g_home_rel;
static int      g_locked;         /* side switch "lock buttons" */
static Uint32   g_lock_toast;
static int      g_fn = -1, g_on = -1;   /* function and state last applied */

int keys_buttons_locked(void) { return g_locked; }
int shell_buttons_locked(void) { return g_locked; }

/* ---- side switch ---- */

static void set_dnd(int on) {
    if (prefs_get()->dnd == on) return;
    sys_prefs_t p = *prefs_get();
    p.dnd = on;
    sys_hw_prefs_save(&p);
}

/* Puts function fn into state on (on = 0 is the neutral state). */
static void apply(app_ctx_t *ctx, int fn, int on) {
    switch (fn) {
    case SIDE_FN_SILENT:  sys_hw_set_speaker_mute(on); break;
    case SIDE_FN_LOCK:
        g_locked = on;
        if (on && ctx->current == DOMAIN_GAMES) game_overlay_pause();   /* nothing plays on in a pocket */
        break;
    case SIDE_FN_DND:     set_dnd(on); break;
    case SIDE_FN_PERF:    break;   /* below: needs the neutral profile from prefs */
    case SIDE_FN_LIGHTS:  leds_set_dark(!on); break;   /* on = lights follow the template */
    case SIDE_FN_STEALTH: sys_hw_set_speaker_mute(on); leds_set_dark(on); break;
    default: break;
    }
    if (fn == SIDE_FN_PERF) sys_hw_set_cpu_profile(on ? SYS_CPU_TURBO : prefs_get()->cpu_profile);
}

static void unapply(int fn) {   /* leaving a function (settings changed it) */
    if (fn == SIDE_FN_SILENT || fn == SIDE_FN_STEALTH) sys_hw_set_speaker_mute(0);
    if (fn == SIDE_FN_LIGHTS || fn == SIDE_FN_STEALTH) leds_set_dark(0);
    if (fn == SIDE_FN_LOCK) g_locked = 0;
    if (fn == SIDE_FN_PERF) sys_hw_set_cpu_profile(prefs_get()->cpu_profile);
}

static const char *flip_toast(int fn, int on) {
    switch (fn) {
    case SIDE_FN_SILENT:  return on ? "Silent on" : "Silent off";
    case SIDE_FN_LOCK:    return on ? "Buttons locked" : "Buttons unlocked";
    case SIDE_FN_DND:     return on ? "Do not disturb on" : "Do not disturb off";
    case SIDE_FN_PERF:    return on ? "Performance on" : "Performance off";
    case SIDE_FN_LIGHTS:  return on ? "Lights on" : "Lights off";
    case SIDE_FN_STEALTH: return on ? "Silent, lights off" : "Sound and lights on";
    default:              return NULL;
    }
}

/* ---- a mute or unmute by hand, kept over a restart of the UI ---- */

static int g_say;           /* "muted by the side switch" is still to be said */
static int g_hand = -1;     /* what <run>/side-hand holds: -1 nothing, else the mute set by hand */

static int hand_path(char *p, size_t cap) {
    const char *d = getenv("POCKET_RUN_DIR");
    if (dev_snapshot_active() && !d) return 0;
    snprintf(p, cap, "%s/side-hand", d && d[0] ? d : "/run/pocketos");
    return 1;
}

int keys_switch_mutes(void) { return g_on == 1 && (g_fn == SIDE_FN_SILENT || g_fn == SIDE_FN_STEALTH); }

const char *keys_muted_note(void) { return "Muted by the side switch \xC2\xB7 slide it for sound"; }

void shell_port_give(app_ctx_t *ctx, SDL_Renderer *r, SDL_Surface *surf) {
    const sys_prefs_t *p = prefs_get();
    int mutes = p->side_fn == SIDE_FN_SILENT || p->side_fn == SIDE_FN_STEALTH;
    port_give_t g = {
        .vol = media_mixer_get()->master_vol, .bright = sys_hw_get_brightness(),
        .side = {flip_toast(p->side_fn, 0), flip_toast(p->side_fn, 1)},
        .by_switch = mutes ? keys_muted_note() : NULL,
        .muted_by_switch = sys_hw_speaker_muted() && keys_switch_mutes(),
        .side_fn = p->side_fn, .side_invert = p->side_invert, .cpu = p->cpu_profile,
    };
    port_levels_give(r, surf, ctx->font, app_theme(ctx), &g);
}

static void hand_restore(void) {   /* at start, after the switch was applied */
    char p[256];
    int on = -1, mute = -1;
    FILE *fp = hand_path(p, sizeof(p)) ? fopen(p, "r") : NULL;
    if (fp) {
        if (fscanf(fp, "%d %d", &on, &mute) == 2 && on == g_on && (mute == 0 || mute == 1)) {
            sys_hw_set_speaker_mute(mute);
            g_hand = mute;
        }
        fclose(fp);
    }
    g_say = sys_hw_speaker_muted() && keys_switch_mutes() && !getenv("POCKET_RESUME");
    fprintf(stderr, "[PocketOS] sound at start: %s%s\n", sys_hw_speaker_muted() ? "muted" : "on", g_hand >= 0 ? " (set by hand)" : "");
}

static void hand_note(void) {
    int muted = sys_hw_speaker_muted(), hand = muted != keys_switch_mutes() ? muted : -1;
    char p[256];
    if (hand == g_hand || !hand_path(p, sizeof(p))) return;
    g_hand = hand;
    if (hand < 0) { unlink(p); return; }
    FILE *fp = fopen(p, "w");
    if (!fp) return;
    fprintf(fp, "%d %d\n", g_on, hand);
    fclose(fp);
}

static void side_apply(app_ctx_t *ctx) {
    int flipped = side_switch_poll();
    int fn = prefs_get()->side_fn, on = side_switch_on();
    if (fn == g_fn && on == g_on) return;
    int boot = g_fn < 0;
    if (!boot && fn != g_fn) { unapply(g_fn); flipped = 0; }   /* a settings change: no toast */
    if (fn != SIDE_FN_DND || !boot || on) apply(ctx, fn, on);   /* boot: never clear a dnd set by hand */
    g_fn = fn;
    g_on = on;
    const char *msg = flip_toast(fn, on);
    if (flipped && !boot && msg) {
        ctx->last_input_ms = SDL_GetTicks();   /* a flip is a user action: shown even with dnd on */
        shell_toast(ctx, msg, 0);
    }
}

/* shell_dispatch: 1 = the action is swallowed by "lock buttons". */
int keys_filter(app_ctx_t *ctx, input_action_t act) {
    if (!g_locked || act == ACT_SLEEP || act == ACT_POWER_LONG) return 0;
    Uint32 now = SDL_GetTicks();
    if (!g_lock_toast || now - g_lock_toast > LOCK_TOAST_MS) {
        g_lock_toast = now;
        ctx->last_input_ms = now;
        shell_toast(ctx, "Buttons locked \xC2\xB7 slide the side switch to unlock", 0);
    }
    return 1;
}

/* ---- HOME ---- */

static int home_free(void) { return !settings_home_is_hotkey(); }

static void home_short(app_ctx_t *ctx) {
    int opt = prefs_get()->home_short;   /* 0 recents, 1 pause menu only, 2 off, 3 go home */
    if (opt == 2) return;
    if (switcher_open() || ctx->quick_open) {   /* an overlay first: close it */
        switcher_close();
        ctx->quick_open = 0;
        ctx->notif_open = 0;
        if (opt == 1) return;
    }
    if (opt == 0) {
        sfx_play(SFX_CONFIRM);
        if (game_overlay_recents_key(ctx)) shell_goto(ctx, DOMAIN_HOME);
        return;
    }
    int game = ctx->current == DOMAIN_GAMES && game_overlay_running();
    if (game && game_overlay_playing()) { game_overlay_pause(); sfx_play(SFX_CONFIRM); return; }
    if (opt == 1 || (ctx->current == DOMAIN_HOME && ctx->sp == 0)) return;
    sfx_play(SFX_BACK);
    shell_goto(ctx, DOMAIN_HOME);   /* every screen keeps its own state, as with B */
    if (game_overlay_running()) shell_toast(ctx, "Game paused \xC2\xB7 open games to go back", 0);   /* from the drawer or its music app */
}

static void home_long(app_ctx_t *ctx) {
    int opt = prefs_get()->home_long;    /* 0 app switcher, 1 control center, 2 screenshot, 3 off */
    if (opt == 3) return;
    if (opt == 2) { shot_request(ctx); return; }
    if (ctx->current == DOMAIN_GAMES && game_overlay_playing()) game_overlay_pause();
    if (opt == 1) {
        if (ctx->quick_open) ctx->quick_open = 0;
        else { switcher_close(); cc_open(ctx); }
        return;
    }
    if (switcher_open()) { switcher_close(); return; }
    sfx_play(SFX_CONFIRM);
    if (!switcher_show(ctx)) shell_toast(ctx, "No other apps open yet", 0);
}

void keys_home(app_ctx_t *ctx, input_action_t act) {
    if (!home_free()) return;
    if (act == ACT_HOME_LONG) { g_armed = 0; home_long(ctx); return; }
    g_armed = 1;
    g_home_t0 = SDL_GetTicks();
    g_home_rel = hold_releases();
}

static void side_tick(app_ctx_t *ctx) {
    if (pad_test_active()) return;   /* "Check the controls": the switch does nothing in there */
    int boot = g_fn < 0;
    side_apply(ctx);
    if (boot) hand_restore();
    else hand_note();
    if (!g_say || boot_handover_active()) return;
    g_say = 0;
    if (sys_hw_speaker_muted()) shell_toast(ctx, "Muted by the side switch", 0);
}

void keys_tick(app_ctx_t *ctx) {
    side_tick(ctx);
    switcher_note(ctx);
    if (!g_armed) return;
    if (hold_releases() != g_home_rel) { g_armed = 0; home_short(ctx); }
    else if (SDL_GetTicks() - g_home_t0 >= HOME_HOLD_MS) { g_armed = 0; home_long(ctx); }
}

int keys_animating(void) { return g_armed; }

/* Top-bar status glyphs right to left from rx: lock (lock buttons), mute
 * (speaker silenced), moon (do not disturb), speed (performance). Returns the
 * width used. */
int keys_topbar(app_ctx_t *ctx, SDL_Renderer *r, int rx) {
    const theme_t *th = app_theme(ctx);
    int ic[4], n = 0;
    if (g_locked) ic[n++] = ICON_LOCK;
    if (sys_hw_speaker_muted()) ic[n++] = ICON_MUTE;
    if (prefs_get()->dnd) ic[n++] = ICON_DND;
    if (g_fn == SIDE_FN_PERF && g_on == 1) ic[n++] = ICON_SPEED;
    int x = rx;
    for (int i = 0; i < n; ++i) {
        sprite_icon(r, ic[i], 24, x - 12, TOPBAR_H / 2, th->text);
        x -= 24 + 14;
    }
    return rx - x;
}
