/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd port watchdog: quit hotkeys while a PortMaster port runs (volume and brightness: port_levels.h). */
#pragma once

/* Call once at start (installs SA_NOCLDWAIT for the audio route helper, jack.c). */
void port_watchdog_init(void);
/* <run>/port.pgid path (written by pocket-port-run). */
const char *port_watchdog_pgid_path(void);
/* Port running: set from the main loop's inotify watch on the run dir (or a stat). */
void port_watchdog_set_active(int active);
int  port_watchdog_active(void);
/* Quit bindings from hotkeys.conf: quit_needs_mod = the quit binding is a
 * modifier chord (factory: mod+start), hold = hold the modifier 2 s (off unless the user
 * wants it: MENU is also held for the brightness, and a port that closes then looks like a
 * crash, 2026-12-28), hint = after a second of holding it say which buttons do quit. */
void port_watchdog_configure(int quit_needs_mod, int hold, int hint);

/* Call on every change and when the deadline expires, with the pressed state
 * (1 = down) of the hotkey modifier (factory: MENU) and the quit button (factory:
 * START; -1 = quit off). While a port runs, the quit binding (or the modifier
 * held 2 s) sends SIGTERM to the port's process group, then SIGKILL 3 s later
 * if anything is left. other: some other button is down; the modifier was then
 * held for a combination (MENU + volume = brightness), and that hold never quits.
 * Returns ms until it needs to be called again, or -1. */
void port_watchdog_signal(int sig);        /* to the whole port; nothing without one */
void port_watchdog_quit(const char *why);   /* ends the port as the quit binding does */
long port_watchdog_tick(int mod, int other, int quit);
