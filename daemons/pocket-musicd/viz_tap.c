/* SPDX-License-Identifier: AGPL-3.0-only */
/* Spectrum of the final mix for the visualiser (viz_shm.h). Runs on the audio
 * thread: a 1024-point FFT every 1024 frames (~21 ms at 48 kHz), no allocation,
 * and only while the UI read the shared file in the last second. */
#define _POSIX_C_SOURCE 200809L
#include "viz_tap.h"
#include "viz_shm.h"

#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define N    1024
#define VIZ_PI_F 3.14159265f

static viz_shm_t *g_shm;
static float g_win[N], g_cos[N / 2], g_sin[N / 2];
static float g_buf[N];
static int   g_fill;
static int   g_lo[VIZ_SHM_BANDS], g_hi[VIZ_SHM_BANDS];
static float g_ref = -40.0f;     /* auto level: loudest band (dB), slow decay */
static float g_hop_s = (float)N / 48000.0f;

void viz_tap_open(unsigned rate) {
    if (!rate) rate = 48000;
    g_hop_s = (float)N / (float)rate;
    for (int i = 0; i < N; ++i) g_win[i] = 0.5f - 0.5f * cosf(2.0f * VIZ_PI_F * (float)i / (float)(N - 1));
    for (int i = 0; i < N / 2; ++i) { g_cos[i] = cosf(2.0f * VIZ_PI_F * (float)i / N); g_sin[i] = -sinf(2.0f * VIZ_PI_F * (float)i / N); }
    /* 40 log-spaced bands, 40 Hz .. 16 kHz; each covers at least one bin. */
    float bin_hz = (float)rate / (float)N, f0 = 40.0f, f1 = 16000.0f;
    int prev = 1;
    for (int b = 0; b < VIZ_SHM_BANDS; ++b) {
        float hi = f0 * powf(f1 / f0, (float)(b + 1) / VIZ_SHM_BANDS);
        int hb = (int)(hi / bin_hz + 0.5f);
        if (hb < prev) hb = prev;
        if (hb > N / 2 - 1) hb = N / 2 - 1;
        g_lo[b] = prev; g_hi[b] = hb;
        prev = hb + 1 < N / 2 - 1 ? hb + 1 : N / 2 - 1;
    }
    if (g_shm) return;
    const char *path = viz_shm_path();
    int fd = open(path, O_RDWR | O_CREAT, 0666);
    if (fd < 0) { fprintf(stderr, "pocket-musicd: viz %s: cannot create\n", path); return; }
    if (ftruncate(fd, sizeof(viz_shm_t)) != 0) { close(fd); return; }
    void *m = mmap(NULL, sizeof(viz_shm_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (m == MAP_FAILED) return;
    g_shm = (viz_shm_t *)m;
    memset(g_shm, 0, sizeof(*g_shm));
    g_shm->magic = VIZ_SHM_MAGIC;
}

static void fft(float *re, float *im) {
    for (int i = 1, j = 0; i < N; ++i) {
        int bit = N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= N; len <<= 1) {
        int half = len >> 1, step = N / len;
        for (int i = 0; i < N; i += len)
            for (int k = 0; k < half; ++k) {
                float wr = g_cos[k * step], wi = g_sin[k * step];
                float xr = re[i + k + half], xi = im[i + k + half];
                float tr = xr * wr - xi * wi, ti = xr * wi + xi * wr;
                re[i + k + half] = re[i + k] - tr; im[i + k + half] = im[i + k] - ti;
                re[i + k] += tr; im[i + k] += ti;
            }
    }
}

static void analyse(void) {
    static float re[N], im[N];
    float sq = 0.0f;
    for (int i = 0; i < N; ++i) { sq += g_buf[i] * g_buf[i]; re[i] = g_buf[i] * g_win[i]; im[i] = 0.0f; }
    fft(re, im);
    float db[VIZ_SHM_BANDS], top = -120.0f;
    for (int b = 0; b < VIZ_SHM_BANDS; ++b) {
        float m = 0.0f;
        for (int k = g_lo[b]; k <= g_hi[b]; ++k) { float p = re[k] * re[k] + im[k] * im[k]; if (p > m) m = p; }
        /* magnitude relative to a full-scale sine through the Hann window (N/4) */
        db[b] = 10.0f * log10f(m / ((float)N * N / 16.0f) + 1e-12f);
        /* treble is naturally quieter: tilt +3 dB per octave so the right side moves */
        db[b] += 3.0f * log2f((float)(b + 1) / 4.0f + 1.0f);
        if (db[b] > top) top = db[b];
    }
    g_ref = top > g_ref ? top : g_ref - 9.0f * g_hop_s;   /* fall 9 dB/s */
    if (g_ref < -70.0f) g_ref = -70.0f;
    const float range = 45.0f;
    float rms = sqrtf(sq / N);
    g_shm->seq++;
    __sync_synchronize();
    for (int b = 0; b < VIZ_SHM_BANDS; ++b) {
        float v = (db[b] - (g_ref - range)) / range;
        if (top < -75.0f) v = 0.0f;   /* silence */
        g_shm->bands[b] = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    }
    g_shm->rms = rms > 1.0f ? 1.0f : rms;
    g_shm->at_ms = viz_shm_now_ms();
    __sync_synchronize();
    g_shm->seq++;
}

void viz_tap_feed(const float *frames, unsigned long long count, unsigned ch) {
    if (!g_shm || !ch) return;
    uint32_t now = viz_shm_now_ms();
    if ((uint32_t)(now - g_shm->want_ms) > 1000u) { g_fill = 0; return; }
    for (unsigned long long i = 0; i < count; ++i) {
        float s = 0.0f;
        for (unsigned c = 0; c < ch && c < 2; ++c) s += frames[i * ch + c];
        g_buf[g_fill++] = ch > 1 ? s * 0.5f : s;
        if (g_fill == N) { analyse(); g_fill = 0; }
    }
}
