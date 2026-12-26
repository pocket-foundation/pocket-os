/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The handheld main loop's sleep (docs/ux/screen-timeout.md "idle wait").
 * Full frame rate only while something moves; otherwise one poll() on the
 * PocketOS-Gamepad evdev node (a second, read-only fd: SDL keeps its own), the
 * power key, the headphone jack and the core/wake.h pipe, with the per-state
 * timeout (media_screen_wait_ms: 1 Hz, 4 Hz on a player; 1.5-2 s screen off).
 * SDL 2.28's dummy video driver turns SDL_WaitEventTimeout into a 1 ms
 * PumpEvents loop, so it is only the fallback (desktop, no pad node). */
#include <SDL.h>
#include "core/screen.h"

/* Sleep for this loop pass (call before draining SDL events). Returns 1 when
 * something may have changed (input, a wake signal, busy: no wait at all),
 * 0 when the wait timed out. *have = 1 when ev holds an event (fallback). */
int main_wait(app_ctx_t *shell, int pwr_fd, int bg_job, Uint32 last_input, SDL_Event *ev, int *have);
/* Shortest frame (ms) for the ~60 fps cap: 33 on the sticks test page (30 fps). */
int main_wait_frame_ms(void);
/* After a timed-out wait with no input: 1 = the frame would be identical to the
 * last one shown (Home, nothing on top, status unchanged): skip render + blit.
 * dark = the screen is off this pass (forgets the last frame). */
int main_wait_skip(app_ctx_t *shell, int woke, int dark);
/* The handheld's buttons are open (looks again every 5 s while they are not). */
int main_wait_pad_ok(void);
