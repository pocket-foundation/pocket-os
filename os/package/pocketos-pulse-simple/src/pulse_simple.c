/* SPDX-License-Identifier: MIT */
/* libpulse-simple.so.0 for PocketOS: the PulseAudio "simple" playback API on top of ALSA.
 *
 * PortMaster ports bundle libraries (libfluidsynth, libmikmod) that were linked against
 * libpulse-simple, often with BIND_NOW, so they fail to load without it. PocketOS runs no
 * sound server (low power), so this library speaks ALSA directly: pa_simple_new opens the
 * "default" PCM, pa_simple_write plays, pa_simple_free closes. Recording is refused.
 * Written for PocketOS from the public API (pulse/simple.h, pulse/sample.h); no PulseAudio
 * code. Symbols carry the PULSE_0 version node, like the real library. */
#include <alsa/asoundlib.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Public PulseAudio ABI (values from the documented enums). */
typedef struct { int format; uint32_t rate; uint8_t channels; } pa_sample_spec;
typedef struct pa_simple { snd_pcm_t *pcm; size_t frame_bytes; unsigned rate; } pa_simple;
enum { PA_STREAM_PLAYBACK = 1 };
enum { PA_SAMPLE_U8 = 0, PA_SAMPLE_S16LE = 3, PA_SAMPLE_S16BE = 4, PA_SAMPLE_FLOAT32LE = 5,
       PA_SAMPLE_FLOAT32BE = 6, PA_SAMPLE_S32LE = 7, PA_SAMPLE_S32BE = 8, PA_SAMPLE_S24LE = 9,
       PA_SAMPLE_S24BE = 10, PA_SAMPLE_S24_32LE = 11, PA_SAMPLE_S24_32BE = 12 };
enum { PA_ERR_ACCESS = 1, PA_ERR_INVALID = 3, PA_ERR_NOTSUPPORTED = 19, PA_ERR_IO = 24 };

#define EXPORT __attribute__((visibility("default")))

static int fmt_of(int f, int *bytes) {
    switch (f) {
    case PA_SAMPLE_U8:        *bytes = 1; return SND_PCM_FORMAT_U8;
    case PA_SAMPLE_S16LE:     *bytes = 2; return SND_PCM_FORMAT_S16_LE;
    case PA_SAMPLE_S16BE:     *bytes = 2; return SND_PCM_FORMAT_S16_BE;
    case PA_SAMPLE_FLOAT32LE: *bytes = 4; return SND_PCM_FORMAT_FLOAT_LE;
    case PA_SAMPLE_FLOAT32BE: *bytes = 4; return SND_PCM_FORMAT_FLOAT_BE;
    case PA_SAMPLE_S32LE:     *bytes = 4; return SND_PCM_FORMAT_S32_LE;
    case PA_SAMPLE_S32BE:     *bytes = 4; return SND_PCM_FORMAT_S32_BE;
    case PA_SAMPLE_S24LE:     *bytes = 3; return SND_PCM_FORMAT_S24_3LE;
    case PA_SAMPLE_S24BE:     *bytes = 3; return SND_PCM_FORMAT_S24_3BE;
    case PA_SAMPLE_S24_32LE:  *bytes = 4; return SND_PCM_FORMAT_S24_LE;
    case PA_SAMPLE_S24_32BE:  *bytes = 4; return SND_PCM_FORMAT_S24_BE;
    default:                  *bytes = 0; return SND_PCM_FORMAT_UNKNOWN;
    }
}

static void set_err(int *error, int e) { if (error) *error = e; }

EXPORT pa_simple *pa_simple_new(const char *server, const char *name, int dir, const char *dev,
                                const char *stream_name, const pa_sample_spec *ss,
                                const void *map, const void *attr, int *error) {
    (void)server; (void)name; (void)stream_name; (void)map; (void)attr;
    if (dir != PA_STREAM_PLAYBACK) { set_err(error, PA_ERR_NOTSUPPORTED); return NULL; }
    int bytes = 0, fmt = ss ? fmt_of(ss->format, &bytes) : SND_PCM_FORMAT_UNKNOWN;
    if (!ss || fmt == SND_PCM_FORMAT_UNKNOWN || !ss->channels || !ss->rate) { set_err(error, PA_ERR_INVALID); return NULL; }
    pa_simple *s = calloc(1, sizeof(*s));
    if (!s) { set_err(error, PA_ERR_IO); return NULL; }
    const char *pcm = getenv("POCKET_PULSE_SIMPLE_PCM");   /* override, e.g. "hw:0,0" */
    if (snd_pcm_open(&s->pcm, pcm && pcm[0] ? pcm : (dev && dev[0] && strchr(dev, ':') ? dev : "default"),
                     SND_PCM_STREAM_PLAYBACK, 0) < 0) { free(s); set_err(error, PA_ERR_ACCESS); return NULL; }
    if (snd_pcm_set_params(s->pcm, (snd_pcm_format_t)fmt, SND_PCM_ACCESS_RW_INTERLEAVED, ss->channels,
                           ss->rate, 1, 100000) < 0) {
        snd_pcm_close(s->pcm); free(s); set_err(error, PA_ERR_NOTSUPPORTED); return NULL;
    }
    s->frame_bytes = (size_t)bytes * ss->channels;
    s->rate = ss->rate;
    set_err(error, 0);
    return s;
}

EXPORT int pa_simple_write(pa_simple *s, const void *data, size_t bytes, int *error) {
    if (!s || !data) { set_err(error, PA_ERR_INVALID); return -1; }
    const char *p = data;
    snd_pcm_uframes_t left = bytes / s->frame_bytes;
    while (left > 0) {
        snd_pcm_sframes_t n = snd_pcm_writei(s->pcm, p, left);
        if (n < 0) {
            if (snd_pcm_recover(s->pcm, (int)n, 1) < 0) { set_err(error, PA_ERR_IO); return -1; }
            continue;
        }
        p += (size_t)n * s->frame_bytes;
        left -= (snd_pcm_uframes_t)n;
    }
    return 0;
}

EXPORT int pa_simple_read(pa_simple *s, void *data, size_t bytes, int *error) {
    (void)s; (void)data; (void)bytes; set_err(error, PA_ERR_NOTSUPPORTED); return -1;
}

EXPORT int pa_simple_drain(pa_simple *s, int *error) {
    if (!s) { set_err(error, PA_ERR_INVALID); return -1; }
    snd_pcm_drain(s->pcm); snd_pcm_prepare(s->pcm); return 0;
}

EXPORT int pa_simple_flush(pa_simple *s, int *error) {
    if (!s) { set_err(error, PA_ERR_INVALID); return -1; }
    snd_pcm_drop(s->pcm); snd_pcm_prepare(s->pcm); return 0;
}

EXPORT uint64_t pa_simple_get_latency(pa_simple *s, int *error) {   /* microseconds */
    snd_pcm_sframes_t d = 0;
    if (!s || snd_pcm_delay(s->pcm, &d) < 0 || d < 0) { set_err(error, s ? 0 : PA_ERR_INVALID); return 0; }
    return s->rate ? (uint64_t)d * 1000000u / s->rate : 0;
}

EXPORT void pa_simple_free(pa_simple *s) {
    if (!s) return;
    snd_pcm_drain(s->pcm);
    snd_pcm_close(s->pcm);
    free(s);
}
