/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* One soft sound of ours inside a running game (an achievement). The game owns the sound device, so it
 * is mixed into what the game plays; UI sounds are blocked there. */
#include <stddef.h>
#include <stdint.h>

void ra_chime_play(void);                                            /* nothing with UI sounds off */
void ra_chime_mix(int16_t *out, size_t frames, int rate, int gain);  /* retroarch_audio.c; gain in percent */
void ra_chime_free(void);
