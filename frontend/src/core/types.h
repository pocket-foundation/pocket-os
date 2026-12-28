/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include "device.h"   /* made from devices/<device>/device.conf */

#define SCREEN_W DEV_SCREEN_W
#define SCREEN_H DEV_SCREEN_H
/* Version shown when /etc/pocketos/version is missing (desktop preview). One constant
 * for Home, Settings and the Control Center. */
#define POCKETOS_VERSION_FALLBACK "1.0.3"
/* Top band and hint bar heights follow the interface (core/ui.h): modern ui
 * 70 / 62, console ui 76 / 72. Runtime values: never use them in a static
 * initialiser. */
int ui_topbar_h(void);
int ui_hintbar_h(void);
#define TOPBAR_H  (ui_topbar_h())
#define HINTBAR_H (ui_hintbar_h())

typedef enum {
    ACT_NONE = 0,
    ACT_UP,
    ACT_DOWN,
    ACT_LEFT,
    ACT_RIGHT,
    ACT_CONFIRM,    /* A / Enter / Z */
    ACT_BACK,       /* B / Esc / X */
    ACT_CTX,        /* X / C (More / Fullscreen toggle / Info) */
    ACT_SEC,        /* Y / V (Select / Up Next / Font size) */
    ACT_L1,         /* L1 / Q (Prev tab / Prev track) */
    ACT_R1,         /* R1 / E (Next tab / Next track) */
    ACT_L2,         /* L2 / [ (Page up / Prev chapter) */
    ACT_R2,         /* R2 / ] (Page down / Next chapter) */
    ACT_SELECT,     /* SELECT / Tab (Jump to Playing Screen) */
    ACT_START,      /* START / M (Global Settings) */
    ACT_QUICK,      /* F (Global Quick Settings) */
    ACT_SEARCH,     /* L3 / '/' / S (Global Search tool) */
    ACT_PLAY_PAUSE, /* Space */
    ACT_VOL_UP,     /* Hardware Vol+ / = */
    ACT_VOL_DOWN,   /* Hardware Vol- / - */
    ACT_BRIGHT_UP,  /* brightness hotkey (pocket-inputd) / 0 */
    ACT_BRIGHT_DOWN,/* brightness hotkey (pocket-inputd) / 9 */
    ACT_THEME,      /* T */
    ACT_SLEEP,      /* Power button short press */
    ACT_QUIT,       /* Ctrl+Q / Window close */
    ACT_SCREENSHOT, /* hotkey (pocket-inputd hotkeys.conf screenshot=) */
    ACT_HOME,       /* HOME key pressed (shell/shell_keys.c times short vs 0.6 s hold) */
    ACT_HOME_LONG,  /* HOME held (snapshots / tests: the hold without waiting) */
    /* In-game shortcuts (pocket-inputd: modifier + button while a game plays;
     * SDL raw 22..30, domains/games/games_hotkeys.c). */
    ACT_GK_PAUSE,   /* Fn+B pause menu */
    ACT_GK_RESET,   /* Fn+A reset */
    ACT_GK_SAVE,    /* Fn+Y a new quick save */
    ACT_GK_LOAD,    /* Fn+X load the newest quick save */
    ACT_GK_SLOT_UP, /* Fn+Up, not used */
    ACT_GK_SLOT_DN, /* Fn+Down, not used */
    ACT_GK_REWIND,  /* Fn+Left the rewind film strip */
    ACT_GK_FFWD,    /* Fn+Right fast forward while held */
    ACT_GK_QUIT,    /* Fn+Start quit (auto save) */
    ACT_GK_MPLAY,   /* Fn+R1 music play / pause (SDL raw 31..33) */
    ACT_GK_MPREV,   /* Fn+L2 previous song */
    ACT_GK_MNEXT,   /* Fn+R2 next song */
    /* F1 / F2: free keys for the current screen (Video Controls: speed / aspect).
     * pocket-inputd consumes them when hotkeys.conf binds them. */
    ACT_F1,         /* F1 / F1 */
    ACT_F2,         /* F2 / F2 */
    ACT_R3,         /* R3 (right stick click): stop in the music / video player */
    ACT_POWER_LONG, /* Power button held 1.2 s: power dialog (shell/power_menu.c) */
} input_action_t;

typedef enum {
    DOMAIN_HOME = 0,
    DOMAIN_GAMES,
    DOMAIN_FILES,
    DOMAIN_MEDIA,
    DOMAIN_EBOOK,
    DOMAIN_SEARCH,
    DOMAIN_SETTINGS,
    DOMAIN_PHOTOS,
    DOMAIN_COVERS,   /* games > covers (domains/games/covers_app.c) */
    DOMAIN_SAVES,      /* save states (domains/games/saves_app.c) */
    DOMAIN_COUNT
} domain_id_t;
