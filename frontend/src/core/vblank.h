/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Panel vblank clock (core/vblank.c). fbdev.c reports every pan that landed
 * (FBIOPAN_DISPLAY returns at the vblank that shows the page) and every start
 * of a frame (after its wait for the last pan); the game loop paces by it
 * (retroarch.c, docs/brick-pro-hardware.md "Frame pacing").
 *
 * The refresh is measured, not assumed: consecutive landings are 1..4
 * periods apart, and the mean period over them is the panel's (~60.0 Hz on
 * the Brick Pro, whatever the display engine's "fps:60.5" says). No pans
 * (desktop, snapshots): vblank_hz() stays 0 and games keep wall-clock pacing. */
#include <SDL.h>

/* fbdev pan thread: a pan landed (now). */
void   vblank_note(void);
Uint64 vblank_now_us(void);   /* CLOCK_MONOTONIC in microseconds */
/* Measured refresh in Hz; 0 until about a second of pans was seen. */
double vblank_hz(void);
/* A writer starts a frame (fbdev, after its wait for the last pan). With
 * pacing on and nothing shown since the last frame began (the core sent no
 * new frame), sleeps until the next predicted vblank, so a paced loop runs
 * once per vblank either way. queued: the last frame was handed over and waits
 * for its vblank, so the queue sets the pace and there is nothing to sleep for. */
void   vblank_frame_begin(int queued);
/* Index of the vblank the current frame began at (counts up by one per
 * vblank; more when frames were missed). */
Uint64 vblank_index(void);
/* Game playing with vblank-locked pacing (1) or not (0, the default). */
void   vblank_pace(int on);
/* A game whose pictures each stay for this many vblanks (retroarch_even.h; 0 = no such game):
 * frames begin at the vblank by the clock, and vblank_hold(), called by the pan thread with a
 * finished picture, waits until the one on the panel has had its time. */
void   vblank_beat(int vblanks);
int    vblank_beaten(void);   /* such a rhythm is on */
void   vblank_hold(void);
