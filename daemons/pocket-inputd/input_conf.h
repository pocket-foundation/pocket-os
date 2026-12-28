/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd user configuration, written by the UI (settings > controls)
 * under <conf dir> = $POCKETOS_CONF_DIR or /mnt/SD1/.pocketos:
 *
 *   sticks.conf   left_center=2048,2048  left_min=0,0  left_max=4095,4095
 *                 left_deadzone=140      (same keys with right_)
 *   buttons.conf  <physical>=<function>  e.g. a=b and b=a (xbox layout)
 *   hotkeys.conf  modifier=menu  quit=mod+start  hold_quits=off
 *                 brightness_down=f1  brightness_up=f2  play_pause=off  screenshot=off
 *                 brightness_menu_vol=on   (modifier + vol+/vol- = brightness, hold repeats)
 *
 * Read at start and again on SIGHUP (the UI sends it after saving). A missing
 * file or key keeps the default; an invalid value is ignored and logged. */
#pragma once

#include "i2c_stick.h"

/* Physical controls, in the order of the pin table (main.c). The first
 * PIN_REMAPPABLE are the ones buttons.conf may remap. */
enum {
    PIN_A, PIN_B, PIN_X, PIN_Y, PIN_L1, PIN_R1, PIN_L2, PIN_R2, PIN_L3, PIN_R3,
    PIN_SELECT, PIN_START,
    PIN_MENU, PIN_VOLDN, PIN_VOLUP, PIN_F1, PIN_F2, PIN_HOME,
    PIN_UP, PIN_DOWN, PIN_LEFT, PIN_RIGHT, PIN_FN,
    PIN_COUNT
};
#define PIN_REMAPPABLE (PIN_START + 1)

typedef struct {
    unsigned       gpio;
    unsigned short code;   /* evdev code it reports by default (0 = hat / switch) */
    const char    *name;   /* config file name */
} pin_def_t;

extern const pin_def_t g_pins[PIN_COUNT];
int pin_by_name(const char *name);   /* -1 if unknown */

/* Hotkey actions (docs/brick-pro-hardware.md "Controls configuration"). quit is handled by port_watchdog.c while a
 * PortMaster port owns the screen; the others are global and reach the UI as
 * virtual keys on the pad (KEY_BRIGHTNESSDOWN / KEY_BRIGHTNESSUP / KEY_MEDIA /
 * HK_KEY_SCREENSHOT, hotkey.h). */
typedef enum { HK_QUIT = 0, HK_BRIGHT_DOWN, HK_BRIGHT_UP, HK_PLAY_PAUSE, HK_SCREENSHOT, HK_COUNT } hk_action_t;
typedef enum { HKB_OFF = 0, HKB_SINGLE, HKB_CHORD } hk_kind_t;
typedef struct { hk_kind_t kind; int pin; } hk_bind_t;

typedef struct {
    stick_cal_t    left, right;
    unsigned short remap[PIN_REMAPPABLE];   /* code reported for each physical button */
    int            modifier;                /* PIN_* */
    int            quit_hold;               /* hold the modifier 2 s = quit port */
    int            bright_mod_vol;          /* modifier + vol+/vol- = brightness up/down */
    hk_bind_t      bind[HK_COUNT];
} input_conf_t;

void input_conf_defaults(input_conf_t *c);
void input_conf_load(input_conf_t *c);   /* defaults, then the three files */
/* 1 if the binding is the factory one (handled elsewhere, not a global hotkey). */
int  input_conf_bind_is_default(hk_action_t a, const hk_bind_t *b);
