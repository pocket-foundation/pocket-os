/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Fills the gaps in the sound of a game that runs slower than it should (retroarch_audio.c; pure
 * math, host-tested by scripts/test-stretch.sh).
 *
 * A game at 90 % speed makes 90 % of the sound, so the queue runs dry and stutters. When asked, a
 * batch gets longer: the sound goes back by 7 to 20 ms, to the place that looks most like what
 * comes next, with a cross-fade. The pitch stays. A batch that needs nothing passes unchanged. */
#include <stddef.h>
#include <stdint.h>

#define RA_STRETCH_FADE 256    /* frames of the cross-fade */
#define RA_STRETCH_MIN  300    /* shortest and longest step back, frames */
#define RA_STRETCH_MAX  880
#define RA_STRETCH_FAR  640    /* shortest one when the queue is nearly empty */
#define RA_STRETCH_IN   2048   /* most frames a call takes */
#define RA_STRETCH_HIST (RA_STRETCH_MAX + 8)

typedef struct {
    int16_t buf[(RA_STRETCH_HIST + RA_STRETCH_IN) * 2];   /* the last sound, then the batch */
    size_t  have;                                         /* frames of the last sound there are */
} ra_stretch_t;

void   ra_stretch_reset(ra_stretch_t *s);
/* n <= RA_STRETCH_IN stereo frames to out (room for n + RA_STRETCH_MAX); returns the frames written.
 * need: 0 = leave it, 1 = longer if a place fits well, 2 = much longer, anyway. */
size_t ra_stretch_run(ra_stretch_t *s, const int16_t *in, size_t n, int need, int16_t *out);
