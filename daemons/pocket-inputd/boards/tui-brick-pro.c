/* SPDX-License-Identifier: GPL-3.0-only
 * Button wiring of the TrimUI Brick Pro. The Makefile takes boards/<DEVICE>.c. */
#include "input_conf.h"

#include <linux/input.h>

/* GPIO numbers from docs/brick-pro-hardware.md §3. */
const pin_def_t g_pins[PIN_COUNT] = {
    [PIN_A] = {108, BTN_EAST, "a"},        [PIN_B] = {109, BTN_SOUTH, "b"},
    [PIN_X] = {114, BTN_NORTH, "x"},       [PIN_Y] = {115, BTN_WEST, "y"},
    [PIN_L1] = {34, BTN_TL, "l1"},         [PIN_R1] = {241, BTN_TR, "r1"},
    [PIN_L2] = {36, BTN_TL2, "l2"},        [PIN_R2] = {37, BTN_TR2, "r2"},
    [PIN_L3] = {135, BTN_THUMBL, "l3"},    [PIN_R3] = {136, BTN_THUMBR, "r3"},
    [PIN_SELECT] = {237, BTN_SELECT, "select"}, [PIN_START] = {238, BTN_START, "start"},
    [PIN_MENU] = {236, BTN_MODE, "menu"},
    [PIN_VOLDN] = {116, KEY_VOLUMEDOWN, "vol-"}, [PIN_VOLUP] = {117, KEY_VOLUMEUP, "vol+"},
    [PIN_F1] = {239, KEY_F1, "f1"},        [PIN_F2] = {240, KEY_F2, "f2"},
    [PIN_HOME] = {242, KEY_HOMEPAGE, "home"},
    [PIN_UP] = {113, 0, "up"},             [PIN_DOWN] = {110, 0, "down"},
    [PIN_LEFT] = {111, 0, "left"},         [PIN_RIGHT] = {112, 0, "right"},
    [PIN_FN] = {243, 0, "fn"},
};
