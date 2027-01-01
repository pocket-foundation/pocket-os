/* SPDX-License-Identifier: AGPL-3.0-only */
#include "dev_snapshot.h"
#include "main_idle.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/hold.h"
#include "core/motion.h"
#include "core/moves.h"
#include "core/side_switch.h"
#include "core/sys_hw.h"
#include "core/types.h"
#include "shell/shell.h"

#define SNAP_MAX_KEYS 512

static input_action_t g_keys[SNAP_MAX_KEYS];
static unsigned char  g_kflag[SNAP_MAX_KEYS];   /* 1 = "home" (press + release), 2 = "switch" (flip the side switch), 3 = "~key" (still held) */
static int  g_nkeys = 0, g_next = 0, g_tail = 8, g_status = 1, g_have_prefs = 0;
static sys_prefs_t g_prefs;

const char *dev_snapshot_path(void) {
    const char *p = getenv("POCKETOS_SNAPSHOT");
    return (p && p[0]) ? p : NULL;
}

static int map_name(const char *s, input_action_t *out) {
    static const struct { const char *name; input_action_t act; } tbl[] = {
        {"up", ACT_UP}, {"down", ACT_DOWN}, {"left", ACT_LEFT}, {"right", ACT_RIGHT},
        {"a", ACT_CONFIRM}, {"b", ACT_BACK}, {"x", ACT_CTX}, {"y", ACT_SEC},
        {"l1", ACT_L1}, {"r1", ACT_R1}, {"l2", ACT_L2}, {"r2", ACT_R2},
        {"select", ACT_SELECT}, {"start", ACT_START}, {"menu", ACT_QUICK},
        {"search", ACT_SEARCH}, {"theme", ACT_THEME}, {"play", ACT_PLAY_PAUSE},
        {"volup", ACT_VOL_UP}, {"voldown", ACT_VOL_DOWN}, {"wait", ACT_NONE},
        {"screenshot", ACT_SCREENSHOT}, {"power", ACT_SLEEP}, {"power-long", ACT_POWER_LONG},
        {"home", ACT_HOME}, {"home-long", ACT_HOME_LONG}, {"switch", ACT_NONE},
        {"fn-b", ACT_GK_PAUSE}, {"fn-a", ACT_GK_RESET}, {"fn-y", ACT_GK_SAVE}, {"fn-x", ACT_GK_LOAD},
        {"fn-up", ACT_GK_SLOT_UP}, {"fn-down", ACT_GK_SLOT_DN}, {"fn-left", ACT_GK_REWIND},
        {"fn-right", ACT_GK_FFWD}, {"fn-start", ACT_GK_QUIT}, {"r3", ACT_R3}, {"f1", ACT_F1}, {"f2", ACT_F2},
        {"fn-r1", ACT_GK_MPLAY}, {"fn-l2", ACT_GK_MPREV}, {"fn-r2", ACT_GK_MNEXT}
    };
    for (size_t i = 0; i < sizeof(tbl) / sizeof(tbl[0]); ++i)
        if (strcmp(s, tbl[i].name) == 0) { *out = tbl[i].act; return 0; }
    return -1;
}

static void parse_keys(void) {
    const char *e = getenv("POCKETOS_KEYS");
    if (!e) return;
    char buf[4096];
    snprintf(buf, sizeof(buf), "%s", e);
    for (char *tok = strtok(buf, ", "); tok && g_nkeys < SNAP_MAX_KEYS; tok = strtok(NULL, ", ")) {
        for (char *c = tok; *c; ++c) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
        input_action_t act;
        int still = tok[0] == '~';   /* "~right": that button was never let go since the key before */
        tok += still;
        if (map_name(tok, &act) != 0) { fprintf(stderr, "[snapshot] unknown key '%s' (ignored)\n", tok); continue; }
        g_kflag[g_nkeys] = !strcmp(tok, "home") ? 1 : !strcmp(tok, "switch") ? 2 : still ? 3 : 0;
        g_keys[g_nkeys++] = act;
    }
}

void dev_snapshot_begin(app_ctx_t *shell) {
    parse_keys();
    const char *f = getenv("POCKETOS_SNAPSHOT_FRAMES");
    if (f && f[0]) { g_tail = atoi(f); if (g_tail < 1) g_tail = 1; }
    sys_hw_prefs_load(&g_prefs);
    g_have_prefs = 1;
    const char *t = getenv("POCKETOS_THEME");
    if (shell && t && t[0]) {
        int want = atoi(t);
        if (want < 0 || want >= THEME_COUNT) {
            fprintf(stderr, "[snapshot] POCKETOS_THEME=%d out of range 0..%d (ignored)\n", want, THEME_COUNT - 1);
        } else {
            /* THEMES[] is static per translation unit: match by name, not address. */
            for (int guard = 0; guard < THEME_COUNT && strcmp(app_theme(shell)->name, THEMES[want].name) != 0; ++guard)
                app_cycle_theme(shell);
        }
    }
    fprintf(stderr, "[snapshot] %d key(s), %d trailing frame(s), theme '%s'\n",
            g_nkeys, g_tail, shell ? app_theme(shell)->name : "?");
}

void dev_snapshot_tick(app_ctx_t *shell) {
    if (g_next < g_nkeys) {
        int fl = g_kflag[g_next];
        input_action_t act = g_keys[g_next++];
        if (fl == 2) side_switch_sim_toggle();
        if (motion_step() > 0 && act != ACT_NONE && fl != 3) hold_note_release();
        if (act != ACT_NONE && motion_step() > 0) main_idle_dispatch(shell, act);   /* a dark screen wakes: the lock screen */
        else if (act != ACT_NONE) shell_dispatch(shell, act);
        if (fl == 1) hold_note_release();   /* a short HOME press: released at once */
    }
}

int dev_snapshot_capture(SDL_Surface *surf) {
    if (g_next < g_nkeys) return 0;
    if (--g_tail > 0) return 0;
    const char *path = dev_snapshot_path();
    if (surf && path && SDL_SaveBMP(surf, path) == 0) {
        fprintf(stderr, "[snapshot] wrote %s\n", path);
        mv_report();
        g_status = 0;
    } else {
        fprintf(stderr, "[snapshot] SDL_SaveBMP(%s) failed: %s\n", path ? path : "?", SDL_GetError());
        g_status = 1;
    }
    return 1;
}

int dev_snapshot_finish(void) {
    if (g_have_prefs && !getenv("POCKETOS_SNAPSHOT_KEEP_PREFS")) {   /* undo prefs written by POCKETOS_THEME / scripted keys */
        sys_prefs_t now;
        sys_hw_prefs_load(&now);
        if (memcmp(&now, &g_prefs, sizeof(now)) != 0) sys_hw_prefs_save(&g_prefs);
    }
    return g_status;
}
