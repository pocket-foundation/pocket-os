/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Core frame pacing (retroarch_tick; docs/brick-pro-hardware.md "Frame pacing").
 *
 * vsync: the core's rate is within 2 % of the measured panel refresh
 * (core/vblank.h; e.g. 60.10 or 59.73 fps on the ~60.0 Hz panel): one core
 * frame per vblank, so no vblank repeats or skips a frame (missed vblanks:
 * retroarch_plan.h). The game then runs refresh / fps faster
 * or slower (at most 2 %); its audio is resampled by skew = fps / refresh
 * with rate control on top (retroarch_drc.h).
 * wall clock: anything else (50 Hz PAL, 54-57 Hz arcade boards, no vblank
 * clock on the desktop): frames by elapsed time at the core's own rate.
 * POCKETOS_VSYNC_PACE=0 (dev) forces wall clock. */

/* Core frames due now (what really runs: retroarch_plan.h); *skew = the
 * audio base ratio. paused: nothing runs and pacing lets go of the vblank. */
int  ra_pace_frames(double fps, int paused, double *skew);
void ra_pace_reset(void);   /* game start / stop */
