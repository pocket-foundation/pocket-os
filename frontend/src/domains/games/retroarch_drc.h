/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Game audio rate control (retroarch_audio.c; pure math, host-tested).
 *
 * The core's samples are resampled (linear) by ratio = out frames per in frame:
 *   ratio = skew * (1 + DRC_MAX * dir),  dir = 1 - fill / target, clamped to -1..1
 * skew: core fps / panel refresh while the game is locked to the vblank (the
 * core then runs that much faster, so its audio is played that much slower;
 * 1 on wall-clock pacing). fill: the SDL queue in frames, smoothed. An empty
 * queue stretches the audio by 0.5 %, a queue at twice the target squeezes it
 * by 0.5 % (RetroArch's "dynamic rate control"): the queue settles near the
 * target and neither runs dry nor grows, at a pitch change under 9 cents.
 * learn: a game that always makes a little more or less sound than the panel's pace uses (Perfect Dark
 * +0.4 %) would keep the queue far from the target. The steady part is learned over some seconds (trim). */
#include <stddef.h>
#include <stdint.h>

#define RA_DRC_MAX    0.005   /* +-0.5 % */
#define RA_DRC_LEARN  4e-6    /* trim per batch at full error: slow, never heard */
#define RA_DRC_SMOOTH 0.05    /* queue fill average: per batch (about one a video frame) */

typedef struct {
    double fill;        /* smoothed queue, frames; < 0 = not primed */
    double pos;         /* resampler: where the next output frame sits between prev and the next input */
    int16_t prev[2];
    int    learn;       /* 1 = learn the steady part; a reset keeps it */
    double trim;        /* learned so far, within +-RA_DRC_MAX */
} ra_drc_t;

void   ra_drc_reset(ra_drc_t *d);
/* Ratio for this batch, from the queue now (frames) and its target. */
double ra_drc_ratio(ra_drc_t *d, double queued, double target, double skew);
/* Resample n stereo frames of in at ratio into out (cap frames). Returns the
 * frames written; *used = input frames consumed (all of them unless out filled up). */
size_t ra_drc_run(ra_drc_t *d, const int16_t *in, size_t n, double ratio, int16_t *out, size_t cap, size_t *used);
