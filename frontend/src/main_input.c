/* SPDX-License-Identifier: AGPL-3.0-only */
/* pocket-inputd virtual pad: raw SDL button index -> action. */
#include "main_input.h"
#include "core/stick.h"
#include "core/ui.h"

input_action_t main_input_joy_btn(Uint8 b) {
    /* SDL numbers raw joystick buttons by evdev code: all codes >= BTN_JOYSTICK
     * (0x120) first, ascending, then every key below it, ascending.  pocket-inputd
     * registers exactly these codes, so the indices are:
     *   0 BTN_SOUTH  1 BTN_EAST   2 BTN_NORTH  3 BTN_WEST   (physical B A X Y)
     *   4 BTN_TL     5 BTN_TR     6 BTN_TL2    7 BTN_TR2
     *   8 BTN_SELECT 9 BTN_START 10 BTN_MODE  11 BTN_THUMBL 12 BTN_THUMBR
     *  13 KEY_F1    14 KEY_F2 (free keys; a hotkeys.conf binding is consumed in pocket-inputd)
     *                             15 KEY_VOLUMEDOWN 16 KEY_VOLUMEUP 17 KEY_HOMEPAGE (HOME: shell_keys.c)
     *  18 KEY_BRIGHTNESSDOWN 19 KEY_BRIGHTNESSUP 20 KEY_MEDIA 21 KEY_SWITCHVIDEOMODE = screenshot  (hotkeys / headset,
     *     daemons/pocket-inputd/hotkey.c; they sort last, so 0..17 never move; modifier + vol+/vol-
     *     also arrives as 19 / 18)
     *  22..30 KEY_KBDILLUMTOGGLE .. KEY_BATTERY (228..236) = in-game shortcuts, modifier +
     *     b a y x up down left right start, only while a game plays (pocket-inputd hotkey.h
     *     HK_KEY_G_*; modifier + l1 there = 21 screenshot)
     *  31..33 KEY_VIDEO_NEXT, KEY_VIDEO_PREV, KEY_BRIGHTNESS_CYCLE (241..243) = music in a game,
     *     modifier + r1 play / pause, + l2 previous, + r2 next (HK_KEY_G_M*)
     * The side switch is not a button: pocket-inputd writes /run/pocketos/side-switch
     * (core/side_switch.h); its EV_SW SW_TABLET_MODE is invisible to SDL.
     * The Brick Pro uses a Nintendo face layout: the bottom button is B and the
     * right button is A, so BTN_SOUTH must act as Back and BTN_EAST as Confirm.
     * The user may swap those two for our screens; games read the pad themselves
     * (retroarch_input.c, ports) and keep their buttons. */
    if (b < 2 && ui_swap_ab()) b ^= 1;
    static const input_action_t tbl[] = {
        ACT_BACK, ACT_CONFIRM, ACT_CTX, ACT_SEC,
        ACT_L1, ACT_R1, ACT_L2, ACT_R2,
        ACT_SELECT, ACT_START, ACT_QUICK, ACT_SEARCH, ACT_R3,
        ACT_F1, ACT_F2, ACT_VOL_DOWN, ACT_VOL_UP, ACT_HOME,
        ACT_BRIGHT_DOWN, ACT_BRIGHT_UP, ACT_PLAY_PAUSE, ACT_SCREENSHOT,
        ACT_GK_PAUSE, ACT_GK_RESET, ACT_GK_SAVE, ACT_GK_LOAD, ACT_GK_SLOT_UP, ACT_GK_SLOT_DN,
        ACT_GK_REWIND, ACT_GK_FFWD, ACT_GK_QUIT,
        ACT_GK_MPLAY, ACT_GK_MPREV, ACT_GK_MNEXT
    };
    return (b < sizeof(tbl) / sizeof(tbl[0])) ? tbl[b] : ACT_NONE;
}

/* Left stick: pocket-inputd's ABS_X / ABS_Y are raw axes 0 / 1 of its pad (SDL
 * numbers absolute axes by evdev code, hats apart); a desktop GameController
 * reports LEFTX / LEFTY. Only the value is stored (core/stick.h): the event
 * itself wakes the main loop, and screens read the stick while they draw. */
void main_input_axis(const SDL_Event *ev, SDL_JoystickID pocket_joy, int have_pad) {
    if (ev->type == SDL_JOYAXISMOTION) {
        int ours = (pocket_joy >= 0) ? (ev->jaxis.which == pocket_joy) : !have_pad;
        if (ours && ev->jaxis.axis < 2) stick_set_left(ev->jaxis.axis, ev->jaxis.value);
    } else if (ev->type == SDL_CONTROLLERAXISMOTION) {
        if (ev->caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) stick_set_left(0, ev->caxis.value);
        else if (ev->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) stick_set_left(1, ev->caxis.value);
    }
}

int main_input_stick_busy(void) { return stick_busy(); }
