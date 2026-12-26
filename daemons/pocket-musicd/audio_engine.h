/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* miniaudio engine + the gapless player stream (player.h). Track ids are
 * chosen by the caller so it can tell which queued track is being heard. */

#include "player.h"

int  audio_init(void);
void audio_shutdown(void);
/* 1 while the engine is up. The ALSA PCM device is only open while something plays. */
int  audio_ready(void);
int  audio_device_on(void);   /* the output device is open */
void audio_rest(void);        /* close it while nothing plays; play / resume open it again */
/* 1 while a track is loaded on the engine (playing or paused). */
int  audio_sound_ready(void);
/* Drop anything queued and play path now. gain = linear ReplayGain (1 = off). */
int  audio_play_file(const char *path, int vol_percent, int id, float gain);
/* Loads a file stopped at pos_sec (used by ACQUIRE to restore the pre-RELEASE track). */
int  audio_load_paused(const char *path, int vol_percent, double pos_sec, int id, float gain);
/* Pre-open the following track: it starts on the sample after the current one
 * ends (xfade_sec 0) or crossfades over its last xfade_sec seconds. */
int  audio_queue_next(const char *path, int id, float gain, int xfade_sec);
int  audio_cancel_next(void);   /* 1 = dropped; 0 = none, or already committed (player.h) */
void audio_set_gain(int id, float gain);
void audio_pause(void);
void audio_resume(void);
void audio_set_volume(int vol_percent);
void audio_state(player_state_t *st);
void audio_get_time(int *pos_sec, int *dur_sec);
int  audio_at_end(void);
void audio_seek_rel(double delta_sec);
void audio_seek_abs(double sec);
void audio_stop_reset(void);
