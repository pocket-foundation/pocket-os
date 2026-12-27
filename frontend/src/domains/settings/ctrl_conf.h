/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "device.h"

/* Controls configuration shared with pocket-inputd (it reads the same files at
 * start and on SIGHUP; formats in docs/brick-pro-hardware.md "Controls
 * configuration"). Files live in prefs_dir() (/mnt/SD1/.pocketos on the
 * handheld): sticks.conf, buttons.conf, hotkeys.conf. Snapshot runs never write. */

#include <stddef.h>

/* Physical controls by config name. The first CTRL_REMAP_N are remappable. */
enum {
    CP_A, CP_B, CP_X, CP_Y, CP_L1, CP_R1, CP_L2, CP_R2, CP_L3, CP_R3, CP_SELECT, CP_START,
    CP_MENU, CP_VOLDN, CP_VOLUP, CP_F1, CP_F2, CP_HOME, CP_UP, CP_DOWN, CP_LEFT, CP_RIGHT,
    CP_COUNT
};
#define CTRL_REMAP_N (CP_START + 1)
const char *ctrl_pin_show(int pin);   /* the same for people: "A", "Vol+", "Up" (four calls stay valid) */
extern const char *const ctrl_pin_name[CP_COUNT];   /* "a", "vol+", "up", ... */

/* ---- sticks.conf ---- */
#define CTRL_RAW_MAX 4095
#define CTRL_DZ_DEF  140
#define CTRL_DZ_MIN  40
#define CTRL_DZ_MAX  400
#define CTRL_DZ_STEP 20
#define CTRL_TRAVEL  DEV_STICK_TRAVEL
#define CTRL_EDGE    0.94f   /* = STICK_EDGE (pocket-inputd) */
typedef struct { int cx, cy, minx, maxx, miny, maxy, dz; } ctrl_stick_t;
void ctrl_stick_default(ctrl_stick_t *s);
void ctrl_sticks_load(ctrl_stick_t st[2]);      /* 0 = left (0x29), 1 = right (0x28) */
int  ctrl_sticks_save(const ctrl_stick_t st[2]);
/* Same mapping as pocket-inputd (per half-axis span, radial deadzone, both
 * axes inverted): *ox / *oy in -1..1, up and left negative. */
void ctrl_stick_scale(const ctrl_stick_t *s, int rx, int ry, float *ox, float *oy);

/* ---- buttons.conf ---- */
typedef struct { int fn[CTRL_REMAP_N]; } ctrl_remap_t;   /* function (CP_*) of each physical button */
void ctrl_remap_default(ctrl_remap_t *m);
void ctrl_remap_load(ctrl_remap_t *m);
int  ctrl_remap_save(const ctrl_remap_t *m);
int  ctrl_remap_valid(const ctrl_remap_t *m);    /* some button is still a and some b */
/* Once per card: 1.0.0 swapped A and B in the pad itself, so in games too. That swap becomes the
 * setting for our screens (swap_ab) and the pad goes back to what is printed on it. */
void ctrl_swap_move(void);
int  ctrl_remap_is_default(const ctrl_remap_t *m);

/* ---- hotkeys.conf ---- */
enum { HKA_QUIT = 0, HKA_BDOWN, HKA_BUP, HKA_PLAY, HKA_SHOT, HKA_COUNT };
enum { HKB_OFF = 0, HKB_SINGLE, HKB_CHORD };
typedef struct { int kind, pin; } ctrl_bind_t;
/* bright_vol: modifier + vol+/vol- = brightness (hotkeys.conf brightness_menu_vol, default on). */
typedef struct { int modifier, quit_hold, bright_vol; ctrl_bind_t b[HKA_COUNT]; } ctrl_hotkeys_t;
extern const char *const ctrl_hk_label[HKA_COUNT];    /* "quit port", ... */
void ctrl_hotkeys_default(ctrl_hotkeys_t *h);
void ctrl_hotkeys_load(ctrl_hotkeys_t *h);
int  ctrl_hotkeys_save(const ctrl_hotkeys_t *h);
int  ctrl_hotkeys_is_default(const ctrl_hotkeys_t *h);
/* Collision gate (REQ §29.3): NULL if the set is safe, else a lowercase
 * sentence naming the clash (written into msg). */
const char *ctrl_hotkeys_conflict(const ctrl_hotkeys_t *h, char *msg, size_t cap);
/* In-game shortcut of modifier + pin ("pause menu", "rewind", ...), NULL if none. */
const char *ctrl_game_chord(int pin);
/* "menu + start", "f1", "off". */
void ctrl_bind_text(const ctrl_hotkeys_t *h, const ctrl_bind_t *b, char *out, size_t cap);
/* Modifiers the user may pick and the bindings an action may cycle through. */
int  ctrl_modifier_next(int cur, int dir);
void ctrl_bind_step(const ctrl_hotkeys_t *h, ctrl_bind_t *b, int dir);


/* 1 when HOME belongs to hotkeys.conf (the modifier or a single-press
 * shortcut): the shell's HOME functions then step aside. Cached until a save. */
int  ctrl_home_is_hotkey(void);

/* SIGHUP to pocket-inputd (/var/run/pocket-inputd.pid) after a save. */
void ctrl_notify_inputd(void);
