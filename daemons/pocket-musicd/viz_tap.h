/* SPDX-License-Identifier: AGPL-3.0-only */
/* Writer side of viz_shm.h: spectrum of the final mix, analysed on the audio thread. */
#pragma once

void viz_tap_open(unsigned sample_rate);
/* Audio thread: interleaved float frames after the EQ. Cheap no-op unless a
 * reader is watching. */
void viz_tap_feed(const float *frames, unsigned long long count, unsigned channels);
