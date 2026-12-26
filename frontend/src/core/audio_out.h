/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* System audio output route (docs/bluetooth-audio.md). pocket-bt-audio writes
 * /run/pocketos/audio-out while an A2DP sink is connected and points ALSA "default"
 * at bluealsa; every new stream then plays on the sink. bluez-alsa allows ONE stream
 * per sink, so over bluetooth one player owns the output at a time: pocket-musicd
 * normally, a video or a game while it runs (they take it from pocket-musicd with
 * RELEASE and give it back with ACQUIRE). UI sounds are off on bluetooth. */

/* Re-reads the route file when it changed (cheap stat, at most every 500 ms).
 * Returns 1 when the route changed since the last call. */
int  audio_out_poll(void);
/* 1 while system audio goes to a bluetooth device. */
int  audio_out_bt(void);
/* Name of the bluetooth device ("" when local). */
const char *audio_out_name(void);

/* A video or a game is about to open audio: on bluetooth, free the single stream by
 * releasing pocket-musicd (no-op on the speaker, where dmix mixes everything). */
void audio_out_take(void);
/* That player closed its audio: give pocket-musicd its stream back (paused). */
void audio_out_give(void);
/* 1 while pocket-musicd is released by audio_out_take(). */
int  audio_out_taken(void);
/* Close and reopen pocket-musicd's stream on the current route, keeping its
 * position; resumes only if it was playing and resume != 0. */
void audio_out_reopen_music(int resume);
