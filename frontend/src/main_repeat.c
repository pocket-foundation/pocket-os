/* SPDX-License-Identifier: AGPL-3.0-only */
#include "main_repeat.h"

#define REPEAT_DELAY_MS 380   /* first repeat: long enough that a tap never repeats */
#define REPEAT_SLOW_MS   90   /* then ~11 steps/s ... */
#define REPEAT_FAST_MS   45   /* ... speeding up after holding for a while */
#define REPEAT_ACCEL_MS 1500
#define REPEAT_VOL_MS   110   /* volume keys: ~9 steps/s, no speed-up (a 0..100 sweep in ~2 s at 5 %) */

static input_action_t g_act = ACT_NONE;
static Uint32 g_down_ms, g_next_ms;

void repeat_press(input_action_t act) {
    if (act != ACT_UP && act != ACT_DOWN && act != ACT_LEFT && act != ACT_RIGHT &&
        act != ACT_VOL_UP && act != ACT_VOL_DOWN) { g_act = ACT_NONE; return; }   /* hold: d-pad and volume repeat */
    g_act = act;
    g_down_ms = SDL_GetTicks();
    g_next_ms = g_down_ms + REPEAT_DELAY_MS;
}

void repeat_release(void) { g_act = ACT_NONE; }

input_action_t repeat_poll(Uint32 now_ms) {
    if (g_act == ACT_NONE || (Sint32)(now_ms - g_next_ms) < 0) return ACT_NONE;
    int vol = g_act == ACT_VOL_UP || g_act == ACT_VOL_DOWN;
    g_next_ms = now_ms + (vol ? REPEAT_VOL_MS : (now_ms - g_down_ms > REPEAT_ACCEL_MS) ? REPEAT_FAST_MS : REPEAT_SLOW_MS);
    return g_act;
}

int repeat_active(void) { return g_act != ACT_NONE; }

/* A lost release (event dropped, pad re-created) must not repeat forever: the
 * pad's own state says whether the held control is still down. */
void repeat_verify(SDL_Joystick *joy) {
    if (g_act == ACT_NONE || !joy) return;
    int vol = g_act == ACT_VOL_UP || g_act == ACT_VOL_DOWN;
    int down = vol ? SDL_JoystickGetButton(joy, g_act == ACT_VOL_UP ? 16 : 15)   /* main_input.c table */
                   : SDL_JoystickGetHat(joy, 0) != SDL_HAT_CENTERED;
    if (!down) g_act = ACT_NONE;
}
