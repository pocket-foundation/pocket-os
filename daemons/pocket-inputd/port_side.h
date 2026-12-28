/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd: the side switch, the lights and the speed while a PortMaster port runs, as the UI does them
 * (frontend/src/shell/shell_keys.c, core/leds.c). What the switch means comes from <run>/port-side, which the UI
 * leaves before the port; when it is back it reads the switch itself. */
#pragma once

void port_side_active(int on);                  /* a port runs / is gone */
void port_side_flip(int raw, int dark, long now);   /* the switch was moved; dark: the screen is off, show nothing */
int  port_side_locked(void);                    /* it stands on "lock buttons", moved there in this port */
int  port_side_muted(void);                     /* the speaker is silent, by the switch or by hand */
void port_side_cpu(int dark);                   /* the speed that belongs to now; dark = the lowest */
void port_side_lights(int dark, int battery);   /* battery: 0 fine, 1 low, 2 nearly empty */
