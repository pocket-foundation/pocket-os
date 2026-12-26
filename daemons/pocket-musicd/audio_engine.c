/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L   /* clock_nanosleep (file backend pacing) */
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include "audio_engine.h"
#include "remote_out.h"
#include "eq.h"
#include "viz_tap.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#define OUT_RATE 48000   /* what the handheld's mixer runs at (asound.conf); miniaudio converts elsewhere */
#define OUT_CH   2

static ma_engine g_engine;         /* has no device of its own: g_dev reads it while something plays */
static ma_device g_dev;            /* open only while g_dev_on */
static ma_sound  g_sound;          /* one sound for the whole session: it reads the player stream */
static int       g_engine_ready = 0;
static int       g_sound_ready  = 0;
static int       g_dev_on = 0;         /* the output device is open (never set for the file backend) */
static int       g_track_loaded = 0;   /* a track is open on the stream (cleared by stop / shutdown) */

/* File backend (desktop tests): POCKET_MUSIC_DUMP=<file> renders the final
 * mix (after the EQ) as raw float32 stereo 48 kHz into <file> instead of
 * opening a device, paced at POCKET_MUSIC_DUMP_SPEED x real time (default 1). */
static FILE     *g_dump;
static pthread_t g_dump_thr;
static _Atomic int g_dump_run;

/* Engine onProcess (audio thread): the EQ runs in place on the final float mix. */
static void on_process(void *user, float *frames, ma_uint64 count) {
    eq_process(user, frames, (unsigned long long)count);
    viz_tap_feed(frames, (unsigned long long)count, ma_engine_get_channels(&g_engine));
}

static void *dump_main(void *arg) {
    (void)arg;
    const char *sp = getenv("POCKET_MUSIC_DUMP_SPEED");
    double speed = sp ? atof(sp) : 1.0;
    if (speed < 0.1) speed = 1.0;
    float buf[480 * 2];
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    long step_ns = (long)(10000000.0 / speed);   /* 480 frames = 10 ms of audio */
    while (g_dump_run) {
        ma_uint64 got = 0;
        ma_engine_read_pcm_frames(&g_engine, buf, 480, &got);
        if (got) fwrite(buf, sizeof(float) * 2, (size_t)got, g_dump);
        next.tv_nsec += step_ns;
        next.tv_sec += next.tv_nsec / 1000000000L;
        next.tv_nsec %= 1000000000L;
#ifdef __APPLE__   /* no clock_nanosleep: sleep the remaining time */
        struct timespec now, rem;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long ns = (next.tv_sec - now.tv_sec) * 1000000000L + (next.tv_nsec - now.tv_nsec);
        if (ns > 0) { rem.tv_sec = ns / 1000000000L; rem.tv_nsec = ns % 1000000000L; nanosleep(&rem, NULL); }
#else
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
#endif
    }
    return NULL;
}

int audio_init(void) {
    if (remote_on()) return 0;   /* a browser plays: no device here (remote_out.h, also below) */
    if (g_engine_ready) return 0;
    ma_engine_config cfg = ma_engine_config_init();
    cfg.onProcess = on_process;
    const char *dump = getenv("POCKET_MUSIC_DUMP");
    if (dump && dump[0]) g_dump = fopen(dump, "ab");
    cfg.noDevice = MA_TRUE;
    cfg.channels = OUT_CH;
    cfg.sampleRate = OUT_RATE;
    if (ma_engine_init(&cfg, &g_engine) != MA_SUCCESS) {
        fprintf(stderr, "pocket-musicd: failed to init miniaudio engine\n");
        if (g_dump) { fclose(g_dump); g_dump = NULL; }
        return -1;
    }
    unsigned rate = ma_engine_get_sample_rate(&g_engine), ch = ma_engine_get_channels(&g_engine);
    eq_configure(rate, ch);
    viz_tap_open(rate);
    if (player_init(rate, ch) != 0 ||
        ma_sound_init_from_data_source(&g_engine, player_source(), MA_SOUND_FLAG_NO_SPATIALIZATION, NULL, &g_sound) != MA_SUCCESS) {
        fprintf(stderr, "pocket-musicd: failed to set up the playback stream\n");
        player_shutdown();
        ma_engine_uninit(&g_engine);
        if (g_dump) { fclose(g_dump); g_dump = NULL; }
        return -1;
    }
    g_sound_ready = 1;
    g_engine_ready = 1;
    if (g_dump) {
        g_dump_run = 1;
        if (pthread_create(&g_dump_thr, NULL, dump_main, NULL) != 0) g_dump_run = 0;
        fprintf(stderr, "pocket-musicd: file backend -> %s (f32 stereo 48 kHz)\n", dump);
    }
    return 0;
}

void audio_shutdown(void) {
    if (remote_on()) { remote_stop(); return; }
    if (!g_engine_ready) return;
    if (g_dump_run) { g_dump_run = 0; pthread_join(g_dump_thr, NULL); }
    audio_rest();
    if (g_sound_ready) { ma_sound_uninit(&g_sound); g_sound_ready = 0; }
    g_track_loaded = 0;
    player_shutdown();
    ma_engine_uninit(&g_engine);
    if (g_dump) { fclose(g_dump); g_dump = NULL; }
    g_engine_ready = 0;
}

int audio_device_on(void) { return g_dev_on; }

static void dev_read(ma_device *d, void *out, const void *in, ma_uint32 frames) {
    (void)d; (void)in;
    ma_engine_read_pcm_frames(&g_engine, out, frames, NULL);
}

/* Nothing plays: close the device. Only stopping it is not enough, because the
 * shared mixer (dmix) keeps the hardware running until its last user closes: 47
 * interrupts a second and a powered codec for as long as the daemon lives. The
 * stream, the track and its position stay as they are. */
void audio_rest(void) {
    if (!g_dev_on) return;
    ma_device_uninit(&g_dev);
    g_dev_on = 0;
}

/* The UI switched the speaker amplifier off in the dark (frontend core/sys_amp.h):
 * the route script brings it back if this output wants it. */
#define AMP_FLAG "/run/pocketos/amp-rest"
static void amp_wake(void) {
    if (g_dump || unlink(AMP_FLAG) != 0) return;
    extern char **environ;
    char *argv[] = {"sh", "-c", "/usr/libexec/pocketos/pocket-audio-route auto >/dev/null 2>&1 </dev/null &", NULL};
    pid_t pid;
    if (posix_spawn(&pid, "/bin/sh", NULL, NULL, argv, environ) == 0) waitpid(pid, NULL, 0);
}

/* A failed start is left to the stall watchdog in main.c, which tries again. */
static void dev_wake(void) {
    amp_wake();
    if (g_dev_on || g_dump) return;
    ma_device_config c = ma_device_config_init(ma_device_type_playback);
    c.playback.format = ma_format_f32;
    c.playback.channels = OUT_CH;
    c.sampleRate = OUT_RATE;
    c.dataCallback = dev_read;
    c.noPreSilencedOutputBuffer = MA_TRUE;   /* the engine fills and clips every frame itself */
    c.noClip = MA_TRUE;
    if (ma_device_init(NULL, &c, &g_dev) != MA_SUCCESS) {
        fprintf(stderr, "pocket-musicd: could not open the audio device\n");
        return;
    }
    g_dev_on = 1;
    if (ma_device_start(&g_dev) != MA_SUCCESS) {
        fprintf(stderr, "pocket-musicd: could not start the audio device\n");
        audio_rest();
    }
}

int audio_ready(void) { return remote_on() || g_engine_ready; }
/* A stream with a track on it: after audio_stop_reset() the stream exists but is
 * empty, and resuming it would report playing with no sound. */
int audio_sound_ready(void) { return remote_on() ? remote_loaded() : g_sound_ready && g_track_loaded; }

int audio_play_file(const char *path, int vol_percent, int id, float gain) {
    if (remote_on()) { if (!path || access(path, R_OK) != 0) return -1; remote_load(id, 0.0, 1); return 0; }
    if (!g_engine_ready || !path || !path[0]) return -1;
    audio_set_volume(vol_percent);
    if (player_open(path, id, gain, 0.0) != 0) { g_track_loaded = 0; return -1; }
    g_track_loaded = 1;
    player_set_paused(0);
    ma_sound_start(&g_sound);
    dev_wake();
    return 0;
}

int audio_load_paused(const char *path, int vol_percent, double pos_sec, int id, float gain) {
    if (remote_on()) { if (!path || access(path, R_OK) != 0) return -1; remote_load(id, pos_sec, 0); return 0; }
    if (!g_engine_ready || !path || !path[0]) return -1;
    audio_set_volume(vol_percent);
    ma_sound_stop(&g_sound);
    player_set_paused(1);
    if (player_open(path, id, gain, pos_sec > 0.0 ? pos_sec : 0.0) != 0) { g_track_loaded = 0; return -1; }
    g_track_loaded = 1;
    return 0;
}

int audio_queue_next(const char *path, int id, float gain, int xfade_sec) {
    if (remote_on()) return remote_arm(id);
    if (!g_engine_ready || !path || !path[0]) return -1;
    return player_arm(path, id, gain, xfade_sec);
}

int  audio_cancel_next(void) { return remote_on() ? remote_cancel_next() : player_cancel_next(); }
void audio_set_gain(int id, float gain) { player_set_gain(id, gain); }

void audio_pause(void) {
    if (remote_on()) { remote_run(0); return; }
    if (!g_sound_ready) return;
    ma_sound_stop(&g_sound);
    player_set_paused(1);
}

void audio_resume(void) {
    if (remote_on()) { remote_run(1); return; }
    if (!g_sound_ready) return;
    player_set_paused(0);
    ma_sound_start(&g_sound);
    dev_wake();
}

void audio_set_volume(int vol_percent) {
    if (vol_percent < 0) vol_percent = 0;
    if (vol_percent > 150) vol_percent = 150;
    player_set_volume((float)vol_percent / 100.0f);
}

void audio_state(player_state_t *st) { if (remote_on()) remote_state(st); else player_poll(st); }

void audio_get_time(int *pos_sec, int *dur_sec) {
    if (!audio_ready()) return;
    player_state_t st;
    audio_state(&st);
    if (pos_sec) *pos_sec = (int)st.pos;
    if (dur_sec && st.len > 0.5) *dur_sec = (int)st.len;
}

int audio_at_end(void) {
    if (!audio_ready()) return 0;
    player_state_t st;
    audio_state(&st);
    return st.ended;
}

void audio_seek_rel(double delta_sec) {
    if (!audio_ready()) return;
    player_state_t st;
    audio_state(&st);
    audio_seek_abs(st.pos + delta_sec);
}

void audio_seek_abs(double target) {
    if (!audio_ready()) return;
    player_state_t st;
    audio_state(&st);
    if (target < 0.0) target = 0.0;
    if (st.len > 0.0 && target > st.len) target = st.len;
    if (remote_on()) remote_seek(target);
    else player_seek(target);
}

void audio_stop_reset(void) {
    if (remote_on()) { remote_stop(); return; }
    g_track_loaded = 0;
    if (!g_sound_ready) return;
    ma_sound_stop(&g_sound);
    player_set_paused(1);
    player_stop();
}

