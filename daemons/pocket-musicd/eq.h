/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* 3-band tone EQ on the engine's final float mix (miniaudio onProcess):
 * bass = low shelf 120 Hz, mid = peaking 1 kHz (Q 0.7), treble = high shelf
 * 8 kHz, each -12..+12 dB. All bands at 0 = bypass: eq_process returns before
 * touching a sample (bit-exact, zero DSP cost). A pre-gain equal to the peak of
 * the combined response is folded into the first active biquad so a boost
 * never pushes a full-scale signal past 0 dBFS; the output is also clamped. */

#define EQ_BANDS  3
#define EQ_MAX_DB 12

/* Call after the engine opens (sample rate + channel count of the mix). */
void eq_configure(unsigned sample_rate, unsigned channels);
/* Thread-safe from any thread; values are clamped to +-EQ_MAX_DB. */
void eq_set(const int db[EQ_BANDS]);
void eq_get(int db[EQ_BANDS]);
int  eq_active(void);   /* 1 when any band is non-zero */
/* ma_engine_process_proc: in-place on interleaved float frames (audio thread). */
void eq_process(void *user, float *frames, unsigned long long frame_count);
