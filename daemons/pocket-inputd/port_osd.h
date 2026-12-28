/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd: the volume and brightness bar, and short lines (side switch, battery), over a PortMaster port, on a display engine layer of its own (the port
 * keeps its page and loses no time). The pictures are the UI's own, left in <run>/bars before the port started
 * (frontend/src/core/port_levels.c); the layer is the one the UI uses over its games (platform/sunxi/fbdev_hud.c). */
#pragma once

enum { OSD_VOL = 0, OSD_VOL_NOTE, OSD_LIGHT, OSD_SIDE, OSD_BATTERY, OSD_HINT };

void port_osd_show(int kind, int value, long now);   /* nothing where there is no picture or no layer */
long port_osd_tick(long now);                                         /* takes it away in time; ms to the next look, -1 = none */
void port_osd_hide(void);
void port_osd_end(void);                                              /* the port is gone */
