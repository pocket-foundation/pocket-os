/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* boot.wav playback through ALSA "default" (dmix) in a forked child, so the
 * animation process can exit after its part of the hand-over while the tail of
 * the sound keeps ringing. */

/* UI-sounds level from the prefs (0 off, 1 subtle, 2 crisp) and master volume
 * (0..150), read from the early mirror the UI writes, else the SD prefs file,
 * else defaults (1, 80). */
void sound_prefs(int *level, int *master_vol);

/* Forks the player. It waits for `marker` (codec + amp initialised; may be
 * NULL) for at most 800 ms, opens the PCM, then reports "started". Returns
 * after the start report (or 1 s): 0 when audio started, -1 otherwise. */
int  sound_start(const char *wav, double gain, const char *marker);
