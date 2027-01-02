/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/games/retroarch_audio.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_chime.h"
#include "domains/games/retroarch_drc.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_perf.h"
#include "domains/games/retroarch_stretch.h"
#include "domains/games/retroarch_tone.h"
#include "domains/media/media_session.h"
#include "core/audio_out.h"

#include <SDL.h>

#define OUT_CHUNK 1024   /* frames resampled per SDL_QueueAudio */
#define ONE_CAP   256    /* retro_audio_sample cores: frames gathered before a batch */

static SDL_AudioDeviceID g_dev;
static int g_rate, g_core_rate, g_open, g_held;
static Uint32 g_target;          /* queue target, frames (rate control, retroarch_drc.h) */
static double g_skew = 1.0;      /* core fps / panel refresh on vsync pacing, else 1 */
static ra_drc_t g_drc;
static int16_t g_one[ONE_CAP * 2];
static size_t g_one_n;
static double g_ahead;           /* sound frames given beyond the time that passed (ra_aud_ahead) */
static int g_heard;              /* the game has made sound since the device was opened */
static int g_slow_ok;            /* a core that may be too slow: stretch when short of sound */
static ra_stretch_t g_st;

/* A queue that starts (or ran) empty would only refill by the 0.5 % of rate
 * control: start it at half the target with silence instead, or at all of it: a new
 * game, whose first picture takes long, and a slow core, which would not fill it up. */
static void prime(int all) {
    static const int16_t zero[512 * 2];
    for (Uint32 left = all ? g_target : g_target / 2; left > 0;) {
        Uint32 n = left > 512 ? 512 : left;
        SDL_QueueAudio(g_dev, zero, n * 4);
        left -= n;
    }
    ra_drc_reset(&g_drc); ra_stretch_reset(&g_st);
    ra_tone_reset();
}

static void dev_open(void) {
    SDL_AudioSpec want = {.freq = g_rate, .format = AUDIO_S16SYS, .channels = 2, .samples = 1024}, have = {0};
    audio_out_take();   /* bluetooth: one stream per sink, so music lets go (docs/bluetooth-audio.md) */
    g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!g_dev) return;
    g_rate = have.freq;
    g_target = (Uint32)(g_rate * 6 / 100);   /* 60 ms (plus the device's 1024-frame buffer) */
    if (g_target < 2048) g_target = 2048;
    prime(1); g_heard = 0;
    SDL_PauseAudioDevice(g_dev, 0);
}

static void dev_close(void) {
    if (g_dev) { SDL_CloseAudioDevice(g_dev); g_dev = 0; }
    audio_out_give();   /* no-op unless audio_out_take() released music */
}

void ra_aud_open(int rate, int heavy) { g_rate = g_core_rate = rate; g_open = 1; g_held = 0; g_skew = 1.0; g_one_n = 0; g_ahead = 0; g_slow_ok = g_drc.learn = heavy; g_drc.trim = 0; dev_open(); }
void ra_aud_slow(void) { if (!g_slow_ok) { g_slow_ok = g_drc.learn = 1; ra_stretch_reset(&g_st); } }
void ra_aud_close(void) { dev_close(); g_open = g_held = 0; }
void ra_aud_skew(double skew) { g_skew = skew > 0.9 && skew < 1.1 ? skew : 1.0; }

int ra_aud_ahead(double fps) {
    static Uint64 last;
    Uint64 now = SDL_GetPerformanceCounter();
    double one = g_core_rate / (fps > 1 ? fps : 60.0);
    g_ahead -= (double)(now - last) * g_core_rate / (double)SDL_GetPerformanceFrequency();
    last = now;
    if (g_ahead < -one || ra_fx_cfg()->ff_mult > 1) g_ahead = -one;   /* lost time is not made up for */
    return g_ahead > one / 2;
}

int ra_aud_low(void) {
    if (!g_dev) return -1;
    return SDL_GetQueuedAudioSize(g_dev) / 4 < g_target * 2 / 5;
}

void retroarch_audio_hold(int hold) {
    hold = hold ? 1 : 0;
    if (!g_open || hold == g_held) return;
    g_held = hold;
    if (hold) dev_close();   /* the queued tail is dropped with the device */
    else dev_open();
}

static void queue(const int16_t *data, size_t frames, double ratio);

size_t ra_aud_batch(const int16_t *data, size_t frames) {
    ra_perf_sound(frames, g_core_rate);
    g_ahead += (double)frames;
    if (!g_dev || !data || frames == 0) return frames;
    if (ra_fx_cfg()->ff_mult > 1) return frames;   /* fast forward: no sound */
    Uint32 q = SDL_GetQueuedAudioSize(g_dev) / 4;
    if (q > g_target * (g_slow_ok ? 5 : 3)) return frames;   /* far behind (a stall caught up on wall-clock pacing): drop */
    if (q == 0) {   /* ran dry (fast forward, a long stall), or the game took long to start */
        int all = g_slow_ok || !g_heard;
        if (g_heard) ra_perf_dry();
        prime(all); q = all ? g_target : g_target / 2;
    }
    g_heard = 1;
    double ratio = ra_drc_ratio(&g_drc, (double)q, (double)g_target, g_skew);
    for (size_t off = 0; g_slow_ok && off < frames;) {
        static int16_t longer[(RA_STRETCH_IN + RA_STRETCH_MAX) * 2];
        size_t n = frames - off > RA_STRETCH_IN ? RA_STRETCH_IN : frames - off;
        int need = off ? 0 : q < g_target * 3 / 10 ? 2 : q < g_target * 6 / 10;
        size_t w = ra_stretch_run(&g_st, data + off * 2, n, need, longer);
        if (w != n) ra_perf_stretch();
        queue(longer, w, ratio);
        off += n;
    }
    if (!g_slow_ok) queue(data, frames, ratio);
    return frames;
}

/* Rate control, filter and volume, then to the device. */
static void queue(const int16_t *data, size_t frames, double ratio) {
    const audio_mixer_t *mx = media_mixer_get();
    int gain = (mx->master_vol * mx->game_vol) / 100;
    int16_t out[OUT_CHUNK * 2];
    for (size_t off = 0; off < frames;) {
        size_t used = 0, n = ra_drc_run(&g_drc, data + off * 2, frames - off, ratio, out, OUT_CHUNK, &used);
        ra_tone_run(out, n, g_rate, ra_fx_cfg()->tone);
        if (gain != 100)
            for (size_t i = 0; i < n * 2; ++i) {
                int s = (out[i] * gain) / 100;
                out[i] = (int16_t)(s > 32767 ? 32767 : (s < -32768 ? -32768 : s));
            }
        ra_chime_mix(out, n, g_rate, mx->master_vol);
        if (n) SDL_QueueAudio(g_dev, out, (Uint32)(n * 4));
        off += used;
        if (!used && !n) break;   /* never: a full chunk always consumes input */
    }
}

/* One frame at a time (retro_audio_sample): gathered, then sent as batches. */
void ra_aud_frame_end(void) {
    if (g_one_n) ra_aud_batch(g_one, g_one_n);
    g_one_n = 0;
}

void ra_aud_sample(int16_t l, int16_t r) {
    g_one[g_one_n * 2] = l; g_one[g_one_n * 2 + 1] = r;
    if (++g_one_n == ONE_CAP) ra_aud_frame_end();
}
