/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd side switch (the two-position "FN" slide switch, GPIO 243).
 *
 * The switch is level based: its raw pin level is debounced (SIDE_DEBOUNCE_MS
 * of a stable level after the last edge), then
 *   - reported on the virtual pad as EV_SW SW_TABLET_MODE = raw level (as before),
 *   - written to <run>/side-switch ("0\n" or "1\n", the RAW level; replaced with
 *     rename(), so an inotify IN_MOVED_TO watch on <run> sees every change),
 *   - logged ("pocket-inputd: side switch level N").
 * Which physical position is "on" is a UI convention (raw 1 = on unless
 * settings > controls > side switch direction is flipped), see
 * docs/brick-pro-hardware.md "Side switch". */
#pragma once

#define SIDE_DEBOUNCE_MS 30

typedef void (*side_emit_fn)(int raw);   /* pad report, called on each committed change */

void side_switch_init(side_emit_fn emit);
/* A level was read (edge, scan or resync): starts / restarts the debounce. */
void side_switch_level(int raw, long now_ms);
/* Commits a level that stayed stable; returns ms until the next call, or -1. */
long side_switch_tick(long now_ms);
/* Last committed raw level (-1 before the first). */
int  side_switch_raw(void);
