/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Gapless / crossfading track stream for pocket-musicd (docs/ux/music-playback.md).
 *
 * One miniaudio data source feeds the engine's single ma_sound from a ~1 s
 * ring of engine-rate float frames. A decode thread keeps the ring full from
 * the current track's ma_decoder; when that decoder ends it carries straight
 * on with the pre-opened next track in the same ring, so the switch lands on
 * the sample boundary (dr_mp3 already drops LAME/Xing encoder delay and
 * padding; FLAC ends at its STREAMINFO length). With a crossfade armed, the
 * last N seconds of the current track are mixed with the head of the next one
 * (equal-power ramp) instead.
 *
 * Gain: one multiply per sample in the ring read = master volume x ReplayGain
 * of the segment being heard (switched exactly at the track boundary); 1.0 is
 * a plain copy. The EQ pre-gain is folded into its first biquad (eq.c).
 *
 * Threads: player_* calls come from the daemon's control threads (serialised
 * by its big lock); the audio thread only reads the ring; the decode thread
 * owns the decoders between calls (guarded by the player mutex). */

#include <stdint.h>

typedef struct {
    int    id;        /* track id being heard (0 = none) */
    double pos;       /* seconds into it */
    double len;       /* its length in seconds, 0 = unknown */
    int    ended;     /* the stream ran dry: current track over, nothing queued */
    int    armed;     /* a next track is open (or fading in) */
} player_state_t;

/* out_rate / channels: the engine's. 0 = ok. */
int   player_init(unsigned out_rate, unsigned channels);
void  player_shutdown(void);
void *player_source(void);   /* ma_data_source* for ma_sound_init_from_data_source */

/* Drop everything queued and start `path` at start_sec. gain: linear (ReplayGain). */
int   player_open(const char *path, int id, float gain, double start_sec);
/* Pre-open the track that follows the current one. xfade_sec 0 = gapless. */
int   player_arm(const char *path, int id, float gain, int xfade_sec);
/* Only while it has not started: 1 = dropped, 0 = nothing armed, or the decoder
 * already runs it (gapless switch / crossfade): it will be heard. */
int   player_cancel_next(void);
/* Seek the track being heard (absolute seconds). -1 when it is already gone
 * from the decoder (inside the last ring second before a gapless switch). */
int   player_seek(double sec);
void  player_stop(void);          /* close everything (STOP) */
void  player_set_paused(int paused);
void  player_set_volume(float v);
void  player_set_gain(int id, float gain);   /* ReplayGain mode changed: re-gain a playing / armed track */
void  player_poll(player_state_t *st);
