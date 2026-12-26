/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L   /* pthread_condattr_setclock, clock_gettime */
/* Gapless / crossfading track stream (player.h). */
#include "player.h"
#include "ffdec.h"
#include "miniaudio.h"

#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHUNK    1024   /* native frames decoded per step */
#define CVT_MAX  8192   /* converter output scratch: 1024 frames at 8 kHz -> 48 kHz, plus slack */
#define MK_N     8      /* segment markers in flight (one per track start / seek) */
#define FADE_BLK 64     /* crossfade gains are exact every 64 frames, linear in between */
#define FILL_MS  200    /* decode wake-up while playing: the ring holds ~1 s */

enum { NS_NONE = 0, NS_OPENING, NS_ARMED, NS_FADE };   /* state of the "next" slot */

typedef struct {
    ma_decoder dec;
    int        open, id;
    float      gain;        /* linear ReplayGain */
    uint64_t   len, pos;    /* native frames; len 0 = unknown */
    uint32_t   rate;        /* native sample rate (channels are converted by the decoder) */
    uint64_t   xf;          /* as the next track: crossfade length in native frames, 0 = gapless */
} trk_t;

/* A segment starts at ring frame `at`: from there the listener hears track
 * `id`, `pos0` frames in (output rate), multiplied by `gain`. */
typedef struct { uint64_t at, pos0, len; int id; float gain; } mark_t;

static ma_data_source_base g_ds;
static ma_pcm_rb g_rb;
static unsigned  g_rate, g_ch;
static int       g_ready;

/* ---- decode side (g_mx) ---- */
static pthread_mutex_t   g_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t    g_cv;
static pthread_t         g_thr;
static int               g_run, g_paused;
static trk_t             g_t[2];
static int               g_ci;          /* slot being decoded */
static int               g_ns;          /* NS_*: the other slot */
static uint64_t          g_fade_pos, g_fade_len;
static mark_t            g_pend;        /* pushed at the next fill once the ring is flushed */
static int               g_pend_on;
static uint64_t          g_written;     /* output frames written to the ring */
static ma_data_converter g_cvt;
static int               g_cvt_ok;
static uint32_t          g_cvt_in;
static float            *g_a, *g_b, *g_o;
static unsigned          g_eof_gen;

/* ---- shared ---- */
static _Atomic unsigned g_flush_req, g_flush_ack;   /* ack != req: the audio thread drops the ring */
static _Atomic unsigned g_eof;                      /* eof generation, 0 = more audio coming */
static _Atomic unsigned g_drained;                  /* eof generation that ran dry */
static mark_t           g_mk[MK_N];
static _Atomic unsigned g_mk_head, g_mk_tail;
static _Atomic float    g_vol = 1.0f;
static _Atomic int      g_gain_id;                  /* live ReplayGain change for the heard track */
static _Atomic float    g_gain_val = 1.0f;
static _Atomic unsigned g_seq;                      /* seqlock over the published segment */
static _Atomic int      g_aud_id;
static _Atomic uint64_t g_seg_at, g_seg_pos0, g_seg_len, g_read;

/* ---- audio thread only ---- */
static float    g_seg_gain = 1.0f;
static uint64_t g_rd;

static void apply_mark(const mark_t *m) {
    g_seg_gain = m->gain;
    atomic_fetch_add(&g_seq, 1);
    atomic_store(&g_aud_id, m->id);
    atomic_store(&g_seg_at, m->at);
    atomic_store(&g_seg_pos0, m->pos0);
    atomic_store(&g_seg_len, m->len);
    atomic_fetch_add(&g_seq, 1);
}

static void take_gain(void) {
    int gid = atomic_load(&g_gain_id);
    if (gid && gid == atomic_load(&g_aud_id)) { g_seg_gain = atomic_load(&g_gain_val); atomic_store(&g_gain_id, 0); }
}

static ma_result src_read(ma_data_source *ds, void *out, ma_uint64 fc, ma_uint64 *pread) {
    (void)ds;
    float *o = out;
    unsigned req = atomic_load(&g_flush_req);
    if (atomic_load(&g_flush_ack) != req) {   /* seek / new track: drop what is queued */
        ma_uint32 av = ma_pcm_rb_available_read(&g_rb);
        if (av) ma_pcm_rb_seek_read(&g_rb, av);
        g_rd += av;
        atomic_store(&g_mk_tail, atomic_load(&g_mk_head));
        atomic_store(&g_flush_ack, req);
    }
    take_gain();
    ma_uint64 done = 0;
    while (done < fc) {
        ma_uint64 n = fc - done;
        unsigned t = atomic_load(&g_mk_tail);
        if (t != atomic_load(&g_mk_head)) {
            const mark_t *m = &g_mk[t % MK_N];
            if (m->at <= g_rd) { apply_mark(m); atomic_store(&g_mk_tail, t + 1); take_gain(); continue; }
            if (m->at - g_rd < n) n = m->at - g_rd;   /* stop exactly on the boundary */
        }
        ma_uint32 got = (ma_uint32)n;
        void *p = NULL;
        if (ma_pcm_rb_acquire_read(&g_rb, &got, &p) != MA_SUCCESS || got == 0) break;
        float g = g_seg_gain * atomic_load(&g_vol);
        size_t ns = (size_t)got * g_ch;
        const float *s = p;
        float *d = o + done * g_ch;
        if (g == 1.0f) memcpy(d, s, ns * sizeof(float));
        else for (size_t i = 0; i < ns; ++i) d[i] = s[i] * g;
        ma_pcm_rb_commit_read(&g_rb, got);
        g_rd += got;
        done += got;
    }
    if (done < fc) {
        memset(o + done * g_ch, 0, (size_t)(fc - done) * g_ch * sizeof(float));
        unsigned e = atomic_load(&g_eof);
        if (e && ma_pcm_rb_available_read(&g_rb) == 0) atomic_store(&g_drained, e);
    }
    atomic_store(&g_read, g_rd);
    if (pread) *pread = fc;
    return MA_SUCCESS;
}

static ma_result src_seek(ma_data_source *ds, ma_uint64 frame) { (void)ds; (void)frame; return MA_SUCCESS; }
static ma_result src_fmt(ma_data_source *ds, ma_format *fmt, ma_uint32 *ch, ma_uint32 *rate, ma_channel *map, size_t cap) {
    (void)ds;
    if (fmt) *fmt = ma_format_f32;
    if (ch) *ch = g_ch;
    if (rate) *rate = g_rate;
    if (map) ma_channel_map_init_standard(ma_standard_channel_map_default, map, cap, g_ch);
    return MA_SUCCESS;
}
static ma_result src_cursor(ma_data_source *ds, ma_uint64 *c) { (void)ds; if (c) *c = 0; return MA_NOT_IMPLEMENTED; }
static ma_result src_len(ma_data_source *ds, ma_uint64 *l) { (void)ds; if (l) *l = 0; return MA_NOT_IMPLEMENTED; }
static ma_data_source_vtable g_vt = {src_read, src_seek, src_fmt, src_cursor, src_len, NULL, 0};

/* ---- decode side ---------------------------------------------------------- */

static void trk_close(trk_t *t) {
    if (t->open) ma_decoder_uninit(&t->dec);
    t->open = 0;
    t->id = 0;
}

static int trk_open(trk_t *t, const char *path, int id, float gain) {
    memset(t, 0, sizeof(*t));
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, g_ch, 0);   /* native rate */
    ma_decoding_backend_vtable *ff[1] = {ffdec_vtable()};   /* opus / m4a / aac / ogg (ffdec.h) */
    if (ffdec_wants(path)) { cfg.ppCustomBackendVTables = ff; cfg.customBackendCount = 1; }
    if (ma_decoder_init_file(path, &cfg, &t->dec) != MA_SUCCESS) {
        fprintf(stderr, "pocket-musicd: failed to open '%s'\n", path);
        return -1;
    }
    ma_uint64 len = 0;
    if (ma_decoder_get_length_in_pcm_frames(&t->dec, &len) != MA_SUCCESS) len = 0;
    t->open = 1;
    t->id = id;
    t->gain = gain > 0.0f ? gain : 1.0f;
    t->len = len;
    t->rate = t->dec.outputSampleRate ? t->dec.outputSampleRate : g_rate;
    return 0;
}

static mark_t mark_for(const trk_t *t, uint64_t pos) {
    mark_t m = {0, 0, 0, t->id, t->gain};
    if (t->rate) { m.pos0 = pos * g_rate / t->rate; m.len = t->len * g_rate / t->rate; }
    return m;
}

static void push_mark(const mark_t *m) {
    unsigned h = atomic_load(&g_mk_head);
    if (h - atomic_load(&g_mk_tail) >= MK_N) return;   /* > 8 track starts inside one ring second */
    g_mk[h % MK_N] = *m;
    g_mk[h % MK_N].at = g_written;
    atomic_store(&g_mk_head, h + 1);
}

static void ring_write(const float *src, uint64_t n) {
    while (n) {
        ma_uint32 k = (ma_uint32)n;
        void *p = NULL;
        if (ma_pcm_rb_acquire_write(&g_rb, &k, &p) != MA_SUCCESS || k == 0) return;
        memcpy(p, src, (size_t)k * g_ch * sizeof(float));
        ma_pcm_rb_commit_write(&g_rb, k);
        g_written += k;
        src += (size_t)k * g_ch;
        n -= k;
    }
}

/* Native-rate frames into the ring. One converter for the whole stream: a
 * gapless switch between tracks of the same rate keeps its phase. */
static void out_frames(const float *in, uint64_t n, uint32_t rate) {
    if (rate == g_rate) { ring_write(in, n); return; }
    if (!g_cvt_ok || g_cvt_in != rate) {
        if (g_cvt_ok) ma_data_converter_uninit(&g_cvt, NULL);
        ma_data_converter_config c = ma_data_converter_config_init(ma_format_f32, ma_format_f32, g_ch, g_ch, rate, g_rate);
        g_cvt_ok = ma_data_converter_init(&c, NULL, &g_cvt) == MA_SUCCESS;
        g_cvt_in = rate;
        if (!g_cvt_ok) return;
    }
    while (n) {
        ma_uint64 fi = n, fo = CVT_MAX;
        if (ma_data_converter_process_pcm_frames(&g_cvt, in, &fi, g_o, &fo) != MA_SUCCESS) return;
        if (fo) ring_write(g_o, fo);
        if (fi == 0 && fo == 0) return;
        in += (size_t)fi * g_ch;
        n -= fi;
    }
}

static uint64_t trk_read(trk_t *t, float *buf, uint64_t want) {
    ma_uint64 got = 0;
    if (ma_decoder_read_pcm_frames(&t->dec, buf, want, &got) != MA_SUCCESS && got == 0) return 0;
    t->pos += got;
    return got;
}

/* Equal-power crossfade of g_a (current, n frames) with the next track. The
 * ring read multiplies by the next track's gain from the fade start on, so
 * the outgoing track carries the ratio of the two ReplayGains. */
static void mix_fade(trk_t *c, trk_t *x, uint64_t n) {
    uint64_t gx = trk_read(x, g_b, n);
    if (gx < n) memset(g_b + gx * g_ch, 0, (size_t)(n - gx) * g_ch * sizeof(float));
    const double hp = 1.5707963267948966;
    float rel = x->gain > 0.0f ? c->gain / x->gain : 1.0f;
    for (uint64_t i = 0; i < n; i += FADE_BLK) {
        uint64_t k = n - i < FADE_BLK ? n - i : FADE_BLK;
        double t0 = (double)(g_fade_pos + i) / (double)g_fade_len, t1 = (double)(g_fade_pos + i + k) / (double)g_fade_len;
        if (t0 > 1.0) t0 = 1.0;
        if (t1 > 1.0) t1 = 1.0;
        float o0 = (float)cos(t0 * hp) * rel, o1 = (float)cos(t1 * hp) * rel, i0 = (float)sin(t0 * hp), i1 = (float)sin(t1 * hp);
        for (uint64_t j = 0; j < k; ++j) {
            float f = (float)j / (float)k, fo = o0 + (o1 - o0) * f, fi = i0 + (i1 - i0) * f;
            float *a = g_a + (i + j) * g_ch;
            const float *b = g_b + (i + j) * g_ch;
            for (unsigned ch = 0; ch < g_ch; ++ch) a[ch] = a[ch] * fo + b[ch] * fi;
        }
    }
    g_fade_pos += n;
}

static void end_of_current(void) {
    trk_t *c = &g_t[g_ci], *x = &g_t[1 - g_ci];
    if (g_ns == NS_ARMED || g_ns == NS_FADE) {   /* carry straight on: the gapless switch */
        int fading = g_ns == NS_FADE;
        trk_close(c);
        g_ci = 1 - g_ci;
        g_ns = NS_NONE;
        atomic_store(&g_eof, 0);
        if (!fading) { mark_t m = mark_for(x, x->pos); push_mark(&m); }
        return;
    }
    if (!atomic_load(&g_eof)) {   /* decoder stays open: a seek back still works */
        if (++g_eof_gen == 0) g_eof_gen = 1;
        atomic_store(&g_eof, g_eof_gen);
    }
}

static void step(void) {
    trk_t *c = &g_t[g_ci], *x = &g_t[1 - g_ci];
    uint64_t want = CHUNK;
    if (g_ns == NS_ARMED && x->xf && c->len) {
        uint64_t fs = c->len > x->xf ? c->len - x->xf : 0;
        if (c->pos >= fs) {
            g_ns = NS_FADE;
            g_fade_pos = 0;
            g_fade_len = c->len > c->pos ? c->len - c->pos : 1;
            mark_t m = mark_for(x, 0);
            push_mark(&m);
        } else if (fs - c->pos < want) {
            want = fs - c->pos;   /* land the fade start on its frame */
        }
    }
    uint64_t got = trk_read(c, g_a, want);
    if (got == 0) { end_of_current(); return; }
    if (g_ns == NS_FADE) mix_fade(c, x, got);
    out_frames(g_a, got, c->rate);
}

/* Returns ms until the next wake-up, -1 = wait for a signal. */
static long fill_locked(void) {
    for (unsigned n = 1;; ++n) {
        if (atomic_load(&g_flush_ack) != atomic_load(&g_flush_req)) return g_paused ? -1 : 10;
        if (g_pend_on) { push_mark(&g_pend); g_pend_on = 0; }
        trk_t *c = &g_t[g_ci];
        if (!c->open) return -1;
        if (atomic_load(&g_eof) && g_ns != NS_ARMED) return -1;
        uint64_t need = (uint64_t)CHUNK * g_rate / (c->rate ? c->rate : g_rate) + 64;
        if (ma_pcm_rb_available_write(&g_rb) < need) return g_paused ? -1 : FILL_MS;
        step();
        if ((n & 3) == 0) {   /* a full refill takes a while on the A53: let control calls in */
            pthread_mutex_unlock(&g_mx);
            sched_yield();
            pthread_mutex_lock(&g_mx);
        }
    }
}

static void *dec_main(void *arg) {
    (void)arg;
    pthread_mutex_lock(&g_mx);
    while (g_run) {
        long ms = fill_locked();
        if (!g_run) break;
        if (ms < 0) { pthread_cond_wait(&g_cv, &g_mx); continue; }
        struct timespec ts;
#ifdef __APPLE__   /* macOS cond vars only time against the wall clock */
        clock_gettime(CLOCK_REALTIME, &ts);
#else
        clock_gettime(CLOCK_MONOTONIC, &ts);
#endif
        ts.tv_nsec += ms * 1000000L;
        ts.tv_sec += ts.tv_nsec / 1000000000L;
        ts.tv_nsec %= 1000000000L;
        pthread_cond_timedwait(&g_cv, &g_mx, &ts);
    }
    pthread_mutex_unlock(&g_mx);
    return NULL;
}

/* Caller holds g_mx. The audio thread empties the ring on its next read. */
static void flush_locked(void) {
    atomic_fetch_add(&g_flush_req, 1);
    atomic_store(&g_eof, 0);
    if (g_cvt_ok) ma_data_converter_reset(&g_cvt);
    g_pend_on = 0;
}

/* ---- control API ---------------------------------------------------------- */

int player_init(unsigned out_rate, unsigned channels) {
    if (g_ready) return 0;
    g_rate = out_rate ? out_rate : 48000;
    g_ch = channels ? channels : 2;
    if (ma_pcm_rb_init(ma_format_f32, g_ch, g_rate, NULL, NULL, &g_rb) != MA_SUCCESS) return -1;   /* 1 s */
    g_a = malloc((size_t)CHUNK * g_ch * sizeof(float));
    g_b = malloc((size_t)CHUNK * g_ch * sizeof(float));
    g_o = malloc((size_t)CVT_MAX * g_ch * sizeof(float));
    ma_data_source_config dc = ma_data_source_config_init();
    dc.vtable = &g_vt;
    if (!g_a || !g_b || !g_o || ma_data_source_init(&dc, &g_ds) != MA_SUCCESS) {
        free(g_a); free(g_b); free(g_o); g_a = g_b = g_o = NULL;
        ma_pcm_rb_uninit(&g_rb);
        return -1;
    }
    memset(g_t, 0, sizeof(g_t));
    g_ci = 0; g_ns = NS_NONE; g_pend_on = 0; g_written = 0; g_rd = 0; g_paused = 1; g_seg_gain = 1.0f;
    atomic_store(&g_flush_req, 0); atomic_store(&g_flush_ack, 0);
    atomic_store(&g_eof, 0); atomic_store(&g_drained, 0);
    atomic_store(&g_mk_head, 0); atomic_store(&g_mk_tail, 0);
    atomic_store(&g_aud_id, 0); atomic_store(&g_seg_at, 0); atomic_store(&g_seg_pos0, 0);
    atomic_store(&g_seg_len, 0); atomic_store(&g_read, 0); atomic_store(&g_gain_id, 0);
    pthread_condattr_t ca;
    pthread_condattr_init(&ca);
#ifndef __APPLE__
    pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
#endif
    pthread_cond_init(&g_cv, &ca);
    pthread_condattr_destroy(&ca);
    g_run = 1;
    if (pthread_create(&g_thr, NULL, dec_main, NULL) != 0) {
        g_run = 0;
        pthread_cond_destroy(&g_cv);
        ma_data_source_uninit(&g_ds);
        ma_pcm_rb_uninit(&g_rb);
        free(g_a); free(g_b); free(g_o); g_a = g_b = g_o = NULL;
        return -1;
    }
    g_ready = 1;
    return 0;
}

/* Call after the ma_sound reading player_source() is gone. */
void player_shutdown(void) {
    if (!g_ready) return;
    pthread_mutex_lock(&g_mx);
    g_run = 0;
    pthread_cond_signal(&g_cv);
    pthread_mutex_unlock(&g_mx);
    pthread_join(g_thr, NULL);
    trk_close(&g_t[0]);
    trk_close(&g_t[1]);
    if (g_cvt_ok) ma_data_converter_uninit(&g_cvt, NULL);
    g_cvt_ok = 0;
    pthread_cond_destroy(&g_cv);
    ma_data_source_uninit(&g_ds);
    ma_pcm_rb_uninit(&g_rb);
    free(g_a); free(g_b); free(g_o);
    g_a = g_b = g_o = NULL;
    g_ready = 0;
}

void *player_source(void) { return &g_ds; }

int player_open(const char *path, int id, float gain, double start_sec) {
    if (!g_ready) return -1;
    pthread_mutex_lock(&g_mx);
    flush_locked();
    trk_close(&g_t[0]);
    trk_close(&g_t[1]);
    g_ns = NS_NONE;
    g_ci = 0;
    trk_t *t = &g_t[0];
    int rc = trk_open(t, path, id, gain);
    if (rc == 0) {
        uint64_t f = start_sec > 0.0 ? (uint64_t)(start_sec * t->rate) : 0;
        if (t->len && f >= t->len) f = t->len - 1;
        if (f && ma_decoder_seek_to_pcm_frame(&t->dec, f) == MA_SUCCESS) t->pos = f;
        g_pend = mark_for(t, t->pos);
    } else {
        memset(&g_pend, 0, sizeof(g_pend));
    }
    g_pend_on = 1;
    pthread_cond_signal(&g_cv);
    pthread_mutex_unlock(&g_mx);
    return rc;
}

int player_arm(const char *path, int id, float gain, int xfade_sec) {
    if (!g_ready) return -1;
    pthread_mutex_lock(&g_mx);
    if (g_ns != NS_NONE || !g_t[g_ci].open) { pthread_mutex_unlock(&g_mx); return -1; }
    int slot = 1 - g_ci;
    g_ns = NS_OPENING;   /* the decode thread leaves the slot alone while we open it */
    pthread_mutex_unlock(&g_mx);
    trk_t *x = &g_t[slot];
    int rc = trk_open(x, path, id, gain);
    pthread_mutex_lock(&g_mx);
    if (rc != 0) { g_ns = NS_NONE; pthread_mutex_unlock(&g_mx); return -1; }
    const trk_t *c = &g_t[g_ci];
    uint64_t xf = 0;
    if (xfade_sec > 0 && c->open && c->len && c->rate == x->rate) {   /* mixing needs one sample rate */
        xf = (uint64_t)xfade_sec * x->rate;
        if (xf > c->len / 2) xf = c->len / 2;
        if (x->len && xf > x->len / 2) xf = x->len / 2;
    }
    x->xf = xf;
    g_ns = NS_ARMED;
    pthread_cond_signal(&g_cv);
    pthread_mutex_unlock(&g_mx);
    return 0;
}

int player_cancel_next(void) {
    if (!g_ready) return 0;
    pthread_mutex_lock(&g_mx);
    int done = g_ns == NS_ARMED;
    if (done) { trk_close(&g_t[1 - g_ci]); g_ns = NS_NONE; }
    pthread_mutex_unlock(&g_mx);
    return done;
}

static int heard_id_locked(void) {
    if (g_pend_on || atomic_load(&g_flush_ack) != atomic_load(&g_flush_req)) return g_pend_on ? g_pend.id : 0;
    return atomic_load(&g_aud_id);
}

int player_seek(double sec) {
    if (!g_ready) return -1;
    pthread_mutex_lock(&g_mx);
    int aud = heard_id_locked();
    trk_t *c = &g_t[g_ci], *x = &g_t[1 - g_ci];
    if (g_ns == NS_FADE && aud == x->id) {             /* the fade is audible: the new track is "current" */
        trk_close(c);
        g_ci = 1 - g_ci;
        g_ns = NS_NONE;
        c = x;
    } else if (!c->open || aud != c->id) {
        pthread_mutex_unlock(&g_mx);
        return -1;
    } else if (g_ns == NS_FADE) {                      /* fade not heard yet: rewind the next track */
        if (ma_decoder_seek_to_pcm_frame(&x->dec, 0) == MA_SUCCESS) { x->pos = 0; g_ns = NS_ARMED; }
        else { trk_close(x); g_ns = NS_NONE; }
    }
    flush_locked();
    uint64_t f = sec > 0.0 ? (uint64_t)(sec * c->rate) : 0;
    if (c->len && f >= c->len) f = c->len - 1;
    if (ma_decoder_seek_to_pcm_frame(&c->dec, f) == MA_SUCCESS) c->pos = f;
    g_pend = mark_for(c, c->pos);
    g_pend_on = 1;
    pthread_cond_signal(&g_cv);
    pthread_mutex_unlock(&g_mx);
    return 0;
}

void player_stop(void) {
    if (!g_ready) return;
    pthread_mutex_lock(&g_mx);
    flush_locked();
    trk_close(&g_t[0]);
    trk_close(&g_t[1]);
    g_ns = NS_NONE;
    g_ci = 0;
    memset(&g_pend, 0, sizeof(g_pend));
    g_pend_on = 1;
    pthread_cond_signal(&g_cv);
    pthread_mutex_unlock(&g_mx);
}

void player_set_paused(int paused) {
    if (!g_ready) return;
    pthread_mutex_lock(&g_mx);
    g_paused = paused ? 1 : 0;
    pthread_cond_signal(&g_cv);
    pthread_mutex_unlock(&g_mx);
}

void player_set_volume(float v) { atomic_store(&g_vol, v < 0.0f ? 0.0f : v); }

void player_set_gain(int id, float gain) {
    if (!g_ready || id == 0 || gain <= 0.0f) return;
    pthread_mutex_lock(&g_mx);
    for (int i = 0; i < 2; ++i) if (g_t[i].open && g_t[i].id == id) g_t[i].gain = gain;
    if (g_pend_on && g_pend.id == id) g_pend.gain = gain;
    atomic_store(&g_gain_val, gain);
    atomic_store(&g_gain_id, id);
    pthread_mutex_unlock(&g_mx);
}

void player_poll(player_state_t *st) {
    memset(st, 0, sizeof(*st));
    if (!g_ready) return;
    pthread_mutex_lock(&g_mx);
    if (g_pend_on || atomic_load(&g_flush_ack) != atomic_load(&g_flush_req)) {   /* not heard yet */
        if (g_pend_on) {
            st->id = g_pend.id;
            st->pos = (double)g_pend.pos0 / g_rate;
            st->len = (double)g_pend.len / g_rate;
        }
    } else {
        unsigned s0, s1;
        int id;
        uint64_t at, pos0, len, rd;
        do {
            s0 = atomic_load(&g_seq);
            id = atomic_load(&g_aud_id);
            at = atomic_load(&g_seg_at);
            pos0 = atomic_load(&g_seg_pos0);
            len = atomic_load(&g_seg_len);
            s1 = atomic_load(&g_seq);
        } while (s0 != s1 || (s0 & 1));
        rd = atomic_load(&g_read);
        st->id = id;
        st->pos = (double)(pos0 + (rd > at ? rd - at : 0)) / g_rate;
        st->len = (double)len / g_rate;
        if (st->len > 0.0 && st->pos > st->len) st->pos = st->len;
    }
    unsigned e = atomic_load(&g_eof);
    st->ended = e && atomic_load(&g_drained) == e;
    st->armed = g_ns != NS_NONE;
    pthread_mutex_unlock(&g_mx);
}
