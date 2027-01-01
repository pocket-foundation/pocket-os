/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd run-dir flags, watched with inotify (no polling):
 *   <run>/screen-off   the UI turned the screen off: stop reading the sticks
 *   <run>/game-active  an in-process game is playing: quicker idle stick rate
 *   <run>/port.pgid    a PortMaster port runs (port_watchdog.c)
 *   <run>/pad-test     "Check the controls" is open (pad_test.c)
 * <run> = $POCKET_RUN_DIR or /run/pocketos. */
#pragma once

enum { RW_SCREEN_OFF = 0, RW_GAME, RW_PORT, RW_PADTEST, RW_COUNT };

/* Returns the inotify fd for poll(), or -1 (then run_watch_refresh() stats). */
int  run_watch_open(void);
void run_watch_close(void);
/* Drain inotify events and re-stat the flags. Returns 1 if any flag changed. */
int  run_watch_refresh(void);
int  run_watch_flag(int which);
int  run_watch_fd(void);
