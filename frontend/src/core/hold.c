/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/hold.h"

#include <SDL.h>
#include <string.h>

static unsigned g_releases;

void     hold_note_release(void) { ++g_releases; }
unsigned hold_releases(void)     { return g_releases; }

int hold_pad_button(int btn) {
    /* main.c opens the pad by name; look it up each time (a few joysticks at
     * most, and only while a hold lasts) so a re-created pad is never stale. */
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        const char *nm = SDL_JoystickNameForIndex(i);
        if (!nm || !strstr(nm, "PocketOS-Gamepad")) continue;
        SDL_Joystick *j = SDL_JoystickFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (j && btn >= 0 && btn < SDL_JoystickNumButtons(j)) return SDL_JoystickGetButton(j, btn) ? 1 : 0;
    }
    return -1;
}

static unsigned g_fkeys;
void hold_fkeys_busy_set(unsigned mask) { g_fkeys = mask; }
unsigned hold_fkeys_busy(void) { return g_fkeys; }
