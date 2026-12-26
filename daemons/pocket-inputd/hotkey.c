/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd hotkey manager (see hotkey.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "hotkey.h"

#include <linux/input.h>
#include <string.h>

static const unsigned short k_vkey[HK_COUNT] = {0, KEY_BRIGHTNESSDOWN, KEY_BRIGHTNESSUP, KEY_MEDIA, HK_KEY_SCREENSHOT};

static hk_emit_pin_fn g_pin_fn;
static hk_emit_key_fn g_key_fn;
static input_conf_t   g_c;
static int            g_global[HK_COUNT];   /* recognised here (non-factory global binding) */
static int            g_defer;              /* a global chord uses the modifier */
static int            g_mod_down;           /* modifier physically held */
static int            g_mod_pending;        /* held back, not yet sent to the pad */
static int            g_mod_chorded;        /* a chord fired during this hold */
static long           g_mod_at;
static int            g_consumed[PIN_COUNT];   /* action + 1 that owns this held pin */
/* modifier + vol+/vol- = brightness (hotkeys.conf brightness_menu_vol): the vol
 * pin is consumed and its brightness key repeats while held. */
static int            g_bright_pin = -1;       /* vol pin held in the chord, or -1 */
static int            g_bright_up;             /* repeat phase: brightness key currently down */
static long           g_bright_at;             /* next repeat edge */

static int            g_game;                  /* <run>/game-active */
static int            g_port;                  /* <run>/port-active: the UI is not running */
static unsigned short g_game_held[PIN_COUNT];  /* in-game shortcut key sent for this held pin */

/* In-game shortcut of a physical pin (by its function after buttons.conf), or 0. */
static unsigned short game_key(int pin) {
    if (pin == PIN_UP) return HK_KEY_G_SLOTUP;
    if (pin == PIN_DOWN) return HK_KEY_G_SLOTDN;
    if (pin == PIN_LEFT) return HK_KEY_G_REWIND;
    if (pin == PIN_RIGHT) return HK_KEY_G_FFWD;
    if (pin >= PIN_REMAPPABLE) return 0;
    switch (g_c.remap[pin]) {
    case BTN_SOUTH: return HK_KEY_G_PAUSE;
    case BTN_EAST:  return HK_KEY_G_RESET;
    case BTN_WEST:  return HK_KEY_G_SAVE;
    case BTN_NORTH: return HK_KEY_G_LOAD;
    case BTN_START: return HK_KEY_G_QUIT;
    case BTN_TL:    return HK_KEY_SCREENSHOT;
    default:        return 0;
    }
}

/* Music shortcut of a physical pin (by its function after buttons.conf), or 0:
 * everywhere the UI runs, a game included; never in a port. */
static unsigned short music_key(int pin) {
    if (g_port || pin >= PIN_REMAPPABLE) return 0;
    switch (g_c.remap[pin]) {
    case BTN_TR:    return HK_KEY_G_MPLAY;
    case BTN_TL2:   return HK_KEY_G_MPREV;
    case BTN_TR2:   return HK_KEY_G_MNEXT;
    default:        return 0;
    }
}

void hk_set_game(int on) { g_game = on ? 1 : 0; }
void hk_set_port(int on) { g_port = on ? 1 : 0; }

static unsigned short bright_key(int pin) { return pin == PIN_VOLUP ? KEY_BRIGHTNESSUP : KEY_BRIGHTNESSDOWN; }

void hk_init(hk_emit_pin_fn pin_fn, hk_emit_key_fn key_fn) {
    g_pin_fn = pin_fn;
    g_key_fn = key_fn;
}

void hk_configure(const input_conf_t *c) {
    for (int p = 0; p < PIN_COUNT; ++p)   /* a reload mid-chord: release its action key */
        if (g_consumed[p] && g_key_fn) g_key_fn(k_vkey[g_consumed[p] - 1], 0);
    if (g_bright_pin >= 0 && g_bright_up && g_key_fn) g_key_fn(bright_key(g_bright_pin), 0);
    g_bright_pin = -1;
    for (int p = 0; p < PIN_COUNT; ++p)
        if (g_game_held[p] && g_key_fn) g_key_fn(g_game_held[p], 0);
    memset(g_game_held, 0, sizeof(g_game_held));
    g_c = *c;
    g_defer = c->bright_mod_vol;
    for (int a = 0; a < HK_COUNT; ++a) {
        g_global[a] = a != HK_QUIT && c->bind[a].kind != HKB_OFF && !input_conf_bind_is_default((hk_action_t)a, &c->bind[a]);
        if (g_global[a] && c->bind[a].kind == HKB_CHORD) g_defer = 1;
    }
    g_mod_down = g_mod_pending = g_mod_chorded = 0;
    memset(g_consumed, 0, sizeof(g_consumed));
}

static void flush_mod(void) {
    if (!g_mod_pending) return;
    g_mod_pending = 0;
    g_pin_fn(g_c.modifier, 1);
}

static int fire(int a, int pin) {
    g_consumed[pin] = a + 1;
    g_key_fn(k_vkey[a], 1);
    return 0;
}

int hk_button(int pin, int pressed, long now_ms) {
    if (pin == g_c.modifier) {
        g_mod_down = pressed;
        if (!g_defer && g_port) return 1;   /* held back wherever the UI runs (music shortcuts), a game included */
        if (pressed) { g_mod_pending = 1; g_mod_chorded = 0; g_mod_at = now_ms; return 0; }
        if (!g_mod_pending) return g_mod_chorded ? 0 : 1;   /* flushed earlier: send the release */
        g_mod_pending = 0;
        if (!g_mod_chorded) { g_pin_fn(pin, 1); g_pin_fn(pin, 0); }   /* a plain tap */
        return 0;
    }
    if (g_game_held[pin]) {   /* an in-game shortcut's button: its key follows, the pad never sees it */
        if (!pressed) { g_key_fn(g_game_held[pin], 0); g_game_held[pin] = 0; }
        return 0;
    }
    if (pin == g_bright_pin) {   /* the vol key of a brightness chord: never reaches the pad */
        if (!pressed) {
            if (g_bright_up) g_key_fn(bright_key(pin), 0);
            g_bright_pin = -1;
        }
        return 0;
    }
    if (pressed && g_c.bright_mod_vol && g_mod_down && g_bright_pin < 0 && (pin == PIN_VOLUP || pin == PIN_VOLDN)) {
        if (g_mod_pending) { g_mod_chorded = 1; g_mod_pending = 0; }   /* the modifier tap is dropped */
        g_bright_pin = pin;
        g_bright_up = 1;
        g_bright_at = now_ms + HK_REPEAT_DELAY_MS;
        g_key_fn(bright_key(pin), 1);
        return 0;
    }
    if (!pressed) {
        int a = g_consumed[pin] - 1;
        if (a < 0) return 1;
        g_consumed[pin] = 0;
        g_key_fn(k_vkey[a], 0);
        return 0;
    }
    for (int a = 0; a < HK_COUNT; ++a) {
        if (!g_global[a] || g_c.bind[a].pin != pin) continue;
        if (g_c.bind[a].kind == HKB_SINGLE) return fire(a, pin);
        if (g_mod_down) {
            if (g_mod_pending) { g_mod_chorded = 1; g_mod_pending = 0; }   /* the modifier never reaches the pad */
            return fire(a, pin);
        }
    }
    unsigned short gk = (g_game && g_mod_down) ? game_key(pin) : 0;
    if (!gk && g_mod_down) gk = music_key(pin);
    if (gk) {   /* user bindings above win; then the in-game and the music shortcuts */
        if (g_mod_pending) { g_mod_chorded = 1; g_mod_pending = 0; }
        g_game_held[pin] = gk;
        g_key_fn(gk, 1);
        return 0;
    }
    flush_mod();   /* modifier + some other button: keep the order for game combos */
    return 1;
}

/* With the brightness chord on, a held modifier is never flushed on time alone:
 * people hold MENU and then reach for vol, often after more than HK_MOD_HOLD_MS.
 * Its tap reaches the pad on release (or before any other button). */
static int hold_flushes(void) { return !g_c.bright_mod_vol && !g_game; }

long hk_deadline(long now_ms) {
    long best = -1;
    if (g_mod_pending && hold_flushes()) {
        long left = g_mod_at + HK_MOD_HOLD_MS - now_ms;
        best = left > 0 ? left : 0;
    }
    if (g_bright_pin >= 0) {
        long left = g_bright_at - now_ms;
        if (left < 0) left = 0;
        if (best < 0 || left < best) best = left;
    }
    return best;
}

void hk_tick(long now_ms) {
    if (g_mod_pending && hold_flushes() && now_ms - g_mod_at >= HK_MOD_HOLD_MS) flush_mod();
    if (g_bright_pin >= 0 && now_ms >= g_bright_at) {   /* repeat: release, then press 20 ms later */
        g_bright_up = !g_bright_up;
        g_key_fn(bright_key(g_bright_pin), g_bright_up);
        g_bright_at = now_ms + (g_bright_up ? HK_REPEAT_MS : 20);
    }
}
