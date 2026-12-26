/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Headless developer snapshot harness (never active on a normal boot).
 *
 *   POCKETOS_SNAPSHOT=/path/out.bmp   enable: dummy video driver, no /dev/fb0,
 *                                     render into an ARGB8888 software surface
 *   POCKETOS_KEYS="right,down,a,wait" one action dispatched per frame
 *   POCKETOS_THEME=<index>            theme to show (prefs file is restored on exit;
 *                                     POCKETOS_SNAPSHOT_KEEP_PREFS=1 leaves it as the run saved it)
 *   POCKETOS_SNAPSHOT_FRAMES=N        frames rendered after the last key (default 8)
 *
 * Used by scripts/snapshot-ui.sh. */

#include <SDL.h>
#include "core/screen.h"

/* Output path when snapshot mode is requested, otherwise NULL. */
const char *dev_snapshot_path(void);

/* Call once after shell_create(): applies POCKETOS_THEME and remembers the
 * on-disk prefs so they can be restored by dev_snapshot_finish(). */
void dev_snapshot_begin(app_ctx_t *shell);

/* Call once per frame before rendering: dispatches the next scripted key. */
void dev_snapshot_tick(app_ctx_t *shell);

/* Call once per frame after rendering. Returns 1 when the snapshot has been
 * written (or failed) and the main loop should exit. */
int dev_snapshot_capture(SDL_Surface *surf);

/* Restores prefs; returns the process exit code (0 = BMP written). */
int dev_snapshot_finish(void);
