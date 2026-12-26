/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The sound filter: a gentle low-pass for raw square waves that are harsh on
 * small speakers and headphones. Kept per system (games_fx_sys.c): light on gb
 * and gbc, off elsewhere (user decision 2026-12-23). */
#include <stddef.h>
#include <stdint.h>

enum { RA_TONE_OFF, RA_TONE_LIGHT, RA_TONE_STRONG, RA_TONE_COUNT };   /* saved by number */

const char *ra_tone_name(int level);
const char *ra_tone_desc(int level);
void ra_tone_reset(void);   /* the sound starts afresh: forget the last samples */
/* In place: interleaved stereo at `rate` Hz. */
void ra_tone_run(int16_t *pcm, size_t frames, int rate, int level);
