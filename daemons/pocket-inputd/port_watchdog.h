/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd port watchdog: quit hotkeys + volume while a PortMaster port runs. */
#pragma once

/* Call once at start (installs SA_NOCLDWAIT for the volume helper children). */
void port_watchdog_init(void);
/* <run>/port.pgid path (written by pocket-port-run). */
const char *port_watchdog_pgid_path(void);
/* Port running: set from the main loop's inotify watch on the run dir (or a stat). */
void port_watchdog_set_active(int active);
int  port_watchdog_active(void);
/* Quit bindings from hotkeys.conf: quit_needs_mod = the quit binding is a
 * modifier chord (factory: mod+start), hold = hold the modifier 2 s. */
void port_watchdog_configure(int quit_needs_mod, int hold);

/* Call on every change and when the deadline expires, with the pressed state
 * (1 = down) of the hotkey modifier (factory: MENU), the quit button (factory:
 * START; -1 = quit off), VOL+ and VOL-. While a port runs, the quit binding
 * (or the modifier held 2 s) sends SIGTERM to the port's process group, then
 * SIGKILL 3 s later if anything is left. VOL+/- step the codec through
 * /usr/libexec/pocketos/pocket-port-volume (the UI's OSD is not running).
 * Returns ms until it needs to be called again, or -1. */
long port_watchdog_tick(int mod, int quit, int vol_up, int vol_down);
