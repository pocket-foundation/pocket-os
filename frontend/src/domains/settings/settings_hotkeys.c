/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> buttons -> shortcuts (REQ §17.3-17.4, collision gate §29.3).
 * Left/Right change the focused row. A set without a clash is saved at once
 * and pocket-inputd reloads it (SIGHUP); a clash stays on screen in red with
 * the reason and is never saved, and B then drops it. Recognition lives in
 * pocket-inputd (hotkey.c, port_watchdog.c) so it works whatever owns the
 * screen; the UI only reads the result (virtual keys). F1 / F2 ship unbound: free keys
 * for screens (ACT_F1 / ACT_F2) until a shortcut here takes them. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/ctrl_conf.h"
#include "core/dev_mode.h"
#include "core/hold.h"
#include "core/kb.h"
#include "core/prefs.h"
#include "core/ui.h"
#include "core/sfx.h"

#include <stdio.h>
#include <string.h>

enum { R_MOD = 0, R_QUIT, R_HOLD, R_BDOWN, R_BUP, R_BVOL, R_PLAY, R_SHOT, R_TURBO, R_RESET,
       R_G0, R_G_COUNT = 8, R_COUNT = R_G0 + R_G_COUNT };   /* R_G0..: read-only in-game list */

/* Built-in shortcuts (pocket-inputd hotkey.h), shown read-only: the music ones work on
 * every screen, the rest while a game plays. */
static const struct { const char *label, *keys, *where; } k_game[R_G_COUNT] = {
    {"Music: play / pause", "R1", "Everywhere"}, {"Music: previous / next", "L2 / R2", "Everywhere"},
    {"Pause menu", "b", "In games"}, {"Reset game", "a", "In games"}, {"Quick save / load the last one", "Y / X", "In games"},
    {"Rewind / fast forward", "Left / right", "In games"},
    {"Screenshot", "L1", "In games"}, {"Quit game (auto save)", "Start", "In games"},
};

static ctrl_hotkeys_t g_hk;
static void tell_busy(void);
static int turbo_shown(void);
static void turbo_save(int v);
static int turbo_next(int v, int dir);
static int  g_sel;
static int  g_first;        /* first visible row (edge scrolling) */
static int  g_bad;          /* the staged set clashes: not saved */
static char g_msg[160];

void hotkeys_open(void) {
    ctrl_hotkeys_load(&g_hk);
    g_sel = 0;
    g_first = 0;
    g_bad = 0;
}

static void commit(app_ctx_t *ctx) {
    g_bad = ctrl_hotkeys_conflict(&g_hk, g_msg, sizeof(g_msg)) != NULL;
    if (g_bad) { sfx_play(SFX_ERROR); return; }
    if (ctrl_hotkeys_save(&g_hk) == 0) { ctrl_notify_inputd(); tell_busy(); }
    else if (!dev_snapshot_active()) shell_toast(ctx, "Couldn't save hotkeys", 1);
}

/* Turbo in games (domains/games/games_turbo.h): a key with a job of its own is not offered, and reads as off. */
static int turbo_taken(int v) {
    int pin = v == 0 ? CP_F1 : CP_F2;
    if (v > 1) return 0;
    if (g_hk.modifier == pin) return 1;
    for (int a = 0; a < HKA_COUNT; ++a) if (g_hk.b[a].kind == HKB_SINGLE && g_hk.b[a].pin == pin) return 1;
    return 0;
}
/* The game asks for this (games_turbo_key()): the choice itself is kept for when the key is free again. */
static void tell_busy(void) { hold_fkeys_busy_set((turbo_taken(0) ? 1u : 0u) | (turbo_taken(1) ? 2u : 0u)); }
void hotkeys_start(void) { ctrl_hotkeys_load(&g_hk); tell_busy(); }

static int turbo_shown(void) { int v = prefs_get()->turbo_key; return turbo_taken(v) ? 2 : v; }
static int turbo_next(int v, int dir) {
    do v = (v + dir + 3) % 3; while (turbo_taken(v));
    return v;
}
static void turbo_save(int v) {
    sys_prefs_t p = *prefs_get();
    p.turbo_key = v;
    sys_hw_prefs_save(&p);
}

static int bind_row(int row) {
    return row == R_QUIT ? HKA_QUIT : row == R_BDOWN ? HKA_BDOWN : row == R_BUP ? HKA_BUP : row == R_SHOT ? HKA_SHOT : HKA_PLAY;
}

int hotkeys_on_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_BACK || act == ACT_QUICK) {
        if (g_bad) shell_toast(ctx, "Shortcuts not changed: fix the clash first", 1);
        return 0;
    }
    if (act == ACT_UP && g_sel > 0) --g_sel;
    else if (act == ACT_DOWN && g_sel < R_COUNT - 1) ++g_sel;
    else if (act == ACT_LEFT || act == ACT_RIGHT || act == ACT_CONFIRM) {
        int dir = act == ACT_LEFT ? -1 : +1;
        if (g_sel >= R_G0) return 1;   /* read-only */
        if (g_sel == R_RESET) {
            if (act != ACT_CONFIRM) return 1;
            ctrl_hotkeys_default(&g_hk);
            turbo_save(0);
            commit(ctx);
            shell_toast(ctx, "Shortcuts back to default", 0);
            return 1;
        }
        if (g_sel == R_TURBO) { if (act != ACT_CONFIRM) turbo_save(turbo_next(turbo_shown(), dir)); return 1; }
        if (g_sel == R_HOLD) g_hk.quit_hold = !g_hk.quit_hold;
        else if (g_sel == R_BVOL) g_hk.bright_vol = !g_hk.bright_vol;
        else if (act == ACT_CONFIRM) return 1;   /* value rows change with left / right */
        else if (g_sel == R_MOD) {
            g_hk.modifier = ctrl_modifier_next(g_hk.modifier, dir);
            /* f1 as the modifier: its own brightness press goes (menu / modifier + vol and f2 still work) */
            if (g_hk.modifier == CP_F1 && g_hk.b[HKA_BDOWN].kind == HKB_SINGLE && g_hk.b[HKA_BDOWN].pin == CP_F1)
                g_hk.b[HKA_BDOWN] = (ctrl_bind_t){HKB_OFF, -1};
        }
        else ctrl_bind_step(&g_hk, &g_hk.b[bind_row(g_sel)], dir);
        commit(ctx);
    }
    return 1;
}

static const char *help(int row) {
    switch (row) {
    case R_MOD:   return "The button you hold for the shortcuts below. Menu also still opens the control center on its own.";
    case R_QUIT:  return "Closes a running port at once. Built-in games quit from their pause menu.";
    case R_HOLD:  return "Holding the modifier for 2 seconds also closes a running port.";
    case R_BDOWN: case R_BUP: return "Works everywhere, also in games. A modifier shortcut is taken from the game.";
    case R_BVOL:  return "Hold the modifier, press volume up or down; hold to repeat. Also in games and ports. "
                         "The modifier then acts on release.";
    case R_PLAY:  return "Plays or pauses music from anywhere, even with the screen off. The headset button does the same.";
    case R_SHOT:  return "Saves the screen as a PNG in the screenshots folder, also in games (the game picture).";
    case R_TURBO: return "In a game, hold it and press a button: the button repeats automatically. To stop turbo, press the key again. Not in ports.";
    case R_RESET: return "Puts every shortcut back the way PocketOS ships.";
    default:      return row < R_G0 + 2 ? "Hold the modifier, then press the button: on any screen, in games too. A note names the song."
                                        : "In a game: hold the modifier, then press the button. Rewind is for NES, SNES, Mega Drive, Game Boy and GBA.";
    }
}

void hotkeys_render(app_ctx_t *ctx, SDL_Renderer *r) {
    char note[48], v[R_COUNT][32], bvol[40];
    snprintf(note, sizeof(note), "Modifier \xC2\xB7 %s", ctrl_pin_show(g_hk.modifier));
    ctrl_panel(ctx, r, "Shortcuts", note);
    snprintf(v[R_MOD], sizeof(v[0]), "%s", ctrl_pin_show(g_hk.modifier));
    snprintf(bvol, sizeof(bvol), "%s + volume: brightness", ctrl_pin_show(g_hk.modifier));
    ctrl_bind_text(&g_hk, &g_hk.b[HKA_QUIT], v[R_QUIT], sizeof(v[0]));
    ctrl_bind_text(&g_hk, &g_hk.b[HKA_BDOWN], v[R_BDOWN], sizeof(v[0]));
    ctrl_bind_text(&g_hk, &g_hk.b[HKA_BUP], v[R_BUP], sizeof(v[0]));
    ctrl_bind_text(&g_hk, &g_hk.b[HKA_PLAY], v[R_PLAY], sizeof(v[0]));
    ctrl_bind_text(&g_hk, &g_hk.b[HKA_SHOT], v[R_SHOT], sizeof(v[0]));
    /* The clash names the newest row; only the focused row is drawn in red. */
    char gk[R_G_COUNT][40];
    for (int i = 0; i < R_G_COUNT; ++i) snprintf(gk[i], sizeof(gk[0]), "%s + %s", ctrl_pin_show(g_hk.modifier), k_game[i].keys);
    ctrl_row_t rows[R_COUNT] = {
        {"Modifier", "Hold it, then press the shortcut", v[R_MOD], 0, 0, 0},
        {ctrl_hk_label[HKA_QUIT], "While a port is running", v[R_QUIT], 0, 0, 0},
        {"Hold modifier to quit", "2 seconds, ports only", NULL, 1, g_hk.quit_hold, 0},
        {ctrl_hk_label[HKA_BDOWN], "Screen backlight", v[R_BDOWN], 0, 0, 0},
        {ctrl_hk_label[HKA_BUP], "Screen backlight", v[R_BUP], 0, 0, 0},
        {bvol, "Hold to repeat, also in ports", NULL, 1, g_hk.bright_vol, 0},
        {ctrl_hk_label[HKA_PLAY], "Music, from anywhere", v[R_PLAY], 0, 0, 0},
        {ctrl_hk_label[HKA_SHOT], "Saved to screenshots", v[R_SHOT], 0, 0, 0},
        {"Turbo key", "Repeats a button in games", turbo_shown() == 2 ? "Off" : turbo_shown() ? "F2" : "F1", 0, 0, 0},
        {"Reset to default", "Menu + start quits, menu + volume brightness, F1 turbo", NULL, 2, 0, 0},
    };
    for (int i = 0; i < R_G_COUNT; ++i) rows[R_G0 + i] = (ctrl_row_t){k_game[i].label, k_game[i].where, gk[i], 3, 0, 0};
    ui_scroll_follow(&g_first, g_sel, PNL_ROWS, R_COUNT);   /* 18 rows, 7 slots: edge scrolling */
    int first = g_first;
    for (int i = first; i < R_COUNT && i < first + PNL_ROWS; ++i) {
        ctrl_row_t row = rows[i];
        row.danger = g_bad && i == g_sel;
        ctrl_row(ctx, r, i - first, &row, i == g_sel);
    }
    if (g_bad) {
        char m[200];
        snprintf(m, sizeof(m), "Not saved: %s. Pick another.", g_msg);
        ctrl_footer(ctx, r, m, 1);
    } else {
        ctrl_footer(ctx, r, help(g_sel), 0);
    }
}

const char *hotkeys_hint(void) {
    if (g_sel == R_RESET) return "[Up/Down] Choose  [A] Reset  [B] Back";
    if (g_sel >= R_G0) return "[Up/Down] Choose  [B] Back";
    if (g_sel == R_HOLD || g_sel == R_BVOL) return "[Up/Down] Choose  [A] Switch  [B] Back";
    return "[Up/Down] Choose  [Left/Right] Change  [B] Back";
}
