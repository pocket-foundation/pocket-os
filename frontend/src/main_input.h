/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <SDL.h>
#include "core/types.h"

/* Raw button index of the PocketOS-Gamepad (pocket-inputd) -> action;
 * F1 / F2 -> ACT_F1 / ACT_F2 (only reach the pad while hotkeys.conf leaves them free). */
input_action_t main_input_joy_btn(Uint8 b);
/* SDL_JOYAXISMOTION / SDL_CONTROLLERAXISMOTION -> left stick state (core/stick.h). */
void main_input_axis(const SDL_Event *ev, SDL_JoystickID pocket_joy, int have_pad);
/* A screen reads the deflected stick: keep the frame rate up (main.c). */
int  main_input_stick_busy(void);
