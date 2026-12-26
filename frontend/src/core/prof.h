/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Dev frame profiler (implemented in shell/shell_prof.c). Costs one branch a
 * call unless armed:
 *   POCKETOS_FRAME_LOG=1   per-transition stats in the UI log (stderr)
 *   POCKETOS_FRAME_LOG=2   ... plus one line per frame
 *   touch /tmp/pocketos-prof           same as 1, on a running device
 *   POCKETOS_BENCH=1 / touch /tmp/pocketos-bench   scripted Home transitions
 * Sections: prof_mark(tag) charges the time since the previous mark (or the
 * frame start) to `tag` (a string literal; at most 16 tags). prof_add() adds
 * time measured elsewhere (the fbdev blit, after the render). */
#include <SDL.h>

int    prof_on(void);
void   prof_mark(const char *tag);
void   prof_add(const char *tag, Uint64 us);
Uint64 prof_us(void);   /* monotonic microseconds */
void   prof_steady(const char *label);   /* this frame belongs to a steady run (video): a line a second */
