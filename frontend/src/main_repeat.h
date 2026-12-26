/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Hold-to-repeat for the D-pad: the pad only reports press and release, so
 * holding a direction (sliders, long lists) repeats it after a short delay. */
#include <SDL.h>
#include "core/types.h"

void           repeat_press(input_action_t act);   /* ignored unless a direction */
void           repeat_release(void);
input_action_t repeat_poll(Uint32 now_ms);         /* ACT_NONE, or a repeated direction to dispatch */
int            repeat_active(void);                /* a direction is held: keep frames coming */
/* pocket-inputd pad: drop the repeat when its hat / volume button reads released. */
void           repeat_verify(SDL_Joystick *joy);
