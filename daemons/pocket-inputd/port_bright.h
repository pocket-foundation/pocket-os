/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd: backlight steps while a PortMaster port owns the screen (the UI,
 * which normally handles KEY_BRIGHTNESS*, is not running). Same panel path as the
 * UI (frontend/src/core/sys_hw.c): /sys/class/disp/disp/attr/lcdbl if present,
 * else the /dev/disp DISP_LCD_{GET,SET}_BRIGHTNESS ioctl. Raw 16..255 in steps of
 * 24 (about the UI's 10 %). Not saved: the UI re-applies its own level when it
 * comes back. No OSD (nothing draws over a port). */
#pragma once

void port_bright_step(int dir);   /* +1 brighter, -1 darker */
