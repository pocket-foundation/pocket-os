/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Core audio for the libretro host (retroarch.c): one SDL queue device, game
 * volume from the mixer, silent while fast forwarding. Closed while
 * the game is not playing (pause drawer, screen off, music over a paused game):
 * an open SDL 2.28 device keeps streaming silence to ALSA even when paused. */
#include <stddef.h>
#include <stdint.h>

/* retroarch_start: the core's sample rate; heavy = it may run below full speed (the cores that draw
 * with the GPU): its sound is made longer when the queue gets short (retroarch_stretch.h). */
void   ra_aud_open(int rate, int heavy);
void   ra_aud_slow(void);         /* another core that turned out to be heavy: as `heavy`, until the game ends */
void   ra_aud_close(void);        /* retroarch_stop */
size_t ra_aud_batch(const int16_t *data, size_t frames);   /* retro_audio_sample_batch */
void   ra_aud_sample(int16_t l, int16_t r);                /* retro_audio_sample (gathered) */
void   ra_aud_frame_end(void);    /* after each retro_run: send what ra_aud_sample gathered */
/* Rate control base: core fps / panel refresh while paced by the vblank, else 1
 * (retroarch_pace.c); the queue fill adds +-0.5 % on top (retroarch_drc.h). */
void   ra_aud_skew(double skew);
/* For a core whose retro_run lasts until its next picture, however much game time that is (Flycast:
 * two frames for a 30 fps game, more while it loads): 1 = the sound it gave is ahead of the clock,
 * let this turn pass. */
int    ra_aud_ahead(double fps);
/* 1 = the queue is getting short (under 40 % of its target), 0 = fine, -1 = no sound plays. */
int    ra_aud_low(void);
