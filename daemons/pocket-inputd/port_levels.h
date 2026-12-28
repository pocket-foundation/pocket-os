/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd: volume and brightness while a PortMaster port owns the screen (the UI, which normally handles the
 * keys, is not running). The same levels and steps as the UI's: volume 5 %, brightness 10 % (below 50 % the picture
 * gets darker, not the backlight). It starts from what the UI left in <run>/volume and <run>/light, and writes what
 * it changed to <run>/port-levels: the UI takes that over and saves it when it comes back (core/port_levels.c). */
#pragma once

void port_levels_active(int on);          /* a port runs / is gone; cheap when nothing changed */
void port_levels_volume(int dir, long now);
void port_levels_light(int dir, long now);
long port_levels_tick(int up, int down, long now);   /* the volume keys, held or not: steps on and repeats. ms to the next, -1 = none */
void port_levels_sound(int on);       /* the speaker's amplifier: on where it may be heard, or off (the port stands still) */
void port_levels_backlight(int on);   /* the screen's light at its level, or none */
