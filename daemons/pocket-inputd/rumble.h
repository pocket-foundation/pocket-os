/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd: rumble. The pad offers FF_RUMBLE, so a port asks for it the usual way (SDL_GameControllerRumble); the
 * kernel hands each effect to us. The motor (DEV_RUMBLE, a GPIO) is only on or off: a weaker rumble is short pulses. */
#pragma once

void rumble_event(int uinput_fd, unsigned short type, unsigned short code, int value, long now);   /* read from the pad's fd */
long rumble_tick(long now);   /* ms to the next look, -1 = at rest */
void rumble_hold(int on);     /* full strength for as long as it is on ("Check the controls") */
void rumble_stop(void);
