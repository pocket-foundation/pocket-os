/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Game speed counters: one line in the UI log each time play stops (pause, quit),
 *   [games] speed: 312 s, speed 100 %, 59.9 shown/s, 3 skipped, core 6.2 ms (max 9.8), draw 2.4 ms (max 3.9)
 * so a "this game is slow" report can be read from the log. "skipped" = game frames
 * that ran but never reached the screen at normal speed (fast forward is not counted).
 * "speed" = time passed in the game against the clock (from its sound; not with fast
 * forward). A core that leaves frames undrawn by itself (PPSSPP) keeps 100 % with fewer shown.
 * POCKETOS_GAME_STATS=1 (dev): also once a second. UI thread only; costs a few adds a frame. */
#include <SDL.h>

void ra_perf_core(int frames, Uint64 us);     /* one turn of the loop ran `frames` core frames in us */
void ra_perf_shown(int skipped, int ff, double fps);   /* a new picture went out; skipped = frames run since the last one but not shown; fps = the core's */
/* Tells a core that asks how fast to go (PPSSPP and Flycast, our patches): with fast forward it draws only what is shown. */
int  ra_perf_env(unsigned cmd, void *data, double fps);
double ra_perf_ff(void);                      /* fast forward: the speed reached in the last full second (2.8 = 2.8x), 0 = not known */
/* The sound a core made: how much time passed in the game, whatever was drawn ("speed" in the log). */
void ra_perf_dry(void);       /* the sound queue ran empty: a gap was heard */
void ra_perf_stretch(void);   /* sound made longer for a slow game (retroarch_stretch.h) */
void ra_perf_sound(size_t frames, int rate);
void ra_perf_draw(Uint64 us);                 /* time spent putting it in the framebuffer */
void ra_perf_pause(void);                     /* play stopped: log and start over */
