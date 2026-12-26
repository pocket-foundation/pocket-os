/* SPDX-License-Identifier: AGPL-3.0-only */
/* Real spectrum for the music visualiser: pocket-musicd analyses the final mix
 * (after the EQ) and publishes 40 log-spaced band levels in a small shared file;
 * the UI maps it and reads it once per frame. No socket traffic per frame.
 *
 * Low power: the daemon only analyses while a reader touched want_ms in the last
 * second, so with the visualiser off screen the audio thread does no FFT. */
#pragma once

#include <stdint.h>

#define VIZ_SHM_BANDS 40
#define VIZ_SHM_MAGIC 0x31565a50u   /* "PZV1" */

typedef struct {
    uint32_t magic;
    volatile uint32_t seq;       /* odd while the writer updates (seqlock) */
    volatile uint32_t want_ms;   /* reader: last read, CLOCK_MONOTONIC ms */
    volatile uint32_t at_ms;     /* writer: time of the last analysed block */
    float bands[VIZ_SHM_BANDS];  /* 0..1, auto-levelled (volume independent) */
    float rms;                   /* 0..1 overall loudness of the block */
} viz_shm_t;

/* POCKET_MUSIC_VIZ, else the music socket path + ".viz". */
const char *viz_shm_path(void);
uint32_t viz_shm_now_ms(void);

/* UI side: copies the latest spectrum when it is fresh (< 250 ms old) and marks
 * the reader as watching. Returns 1 when out was filled, 0 otherwise. */
int viz_shm_read(float out[VIZ_SHM_BANDS], float *rms);
