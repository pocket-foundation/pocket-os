/* SPDX-License-Identifier: AGPL-3.0-only */
/* 3-band biquad tone EQ (RBJ cookbook shelves + peak), see eq.h.
 * Cost when active: <= 3 transposed-direct-form-II biquads per channel per
 * frame (5 mul + 4 add each) plus a clamp; ~0.9 Mflop/s per band at
 * 48 kHz stereo. Coefficients are computed on the command thread and handed
 * to the audio thread through a trylock'd pending slot (the audio thread
 * never blocks: if the lock is busy it keeps the previous set one more block). */
#define _GNU_SOURCE   /* M_PI */
#include "eq.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

#define EQ_MAX_CH 8

typedef struct { float b0, b1, b2, a1, a2; } biquad_t;

typedef struct {
    int      nact;               /* active (non-zero) bands, 0 = bypass */
    biquad_t bq[EQ_BANDS];       /* only bq[0..nact) are used */
} eq_coefs_t;

static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
static int        g_db[EQ_BANDS];
static unsigned   g_rate = 48000, g_ch = 2;
static eq_coefs_t g_pending;              /* guarded by g_mx */
static atomic_int g_has_pending;          /* set under g_mx, cleared by the audio thread */
/* Audio-thread-only state. */
static eq_coefs_t g_cur;
static float      g_z[EQ_BANDS][EQ_MAX_CH][2];
static unsigned   g_proc_ch = 2;

static const double k_freq[EQ_BANDS] = {120.0, 1000.0, 8000.0};

static double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* RBJ: band 0 low shelf (S = 1), 1 peaking (Q = 0.7), 2 high shelf (S = 1). */
static void design(int band, double db, double fs, double c[5]) {
    double A = pow(10.0, db / 40.0), w0 = 2.0 * M_PI * k_freq[band] / fs;
    double cw = cos(w0), sw = sin(w0), b0, b1, b2, a0, a1, a2;
    if (band == 1) {
        double al = sw / (2.0 * 0.7);
        b0 = 1.0 + al * A; b1 = -2.0 * cw; b2 = 1.0 - al * A;
        a0 = 1.0 + al / A; a1 = -2.0 * cw; a2 = 1.0 - al / A;
    } else {
        double al = sw / 2.0 * sqrt(2.0), sa = 2.0 * sqrt(A) * al;
        if (band == 0) {
            b0 = A * ((A + 1) - (A - 1) * cw + sa);
            b1 = 2 * A * ((A - 1) - (A + 1) * cw);
            b2 = A * ((A + 1) - (A - 1) * cw - sa);
            a0 = (A + 1) + (A - 1) * cw + sa;
            a1 = -2 * ((A - 1) + (A + 1) * cw);
            a2 = (A + 1) + (A - 1) * cw - sa;
        } else {
            b0 = A * ((A + 1) + (A - 1) * cw + sa);
            b1 = -2 * A * ((A - 1) + (A + 1) * cw);
            b2 = A * ((A + 1) + (A - 1) * cw - sa);
            a0 = (A + 1) - (A - 1) * cw + sa;
            a1 = 2 * ((A - 1) - (A + 1) * cw);
            a2 = (A + 1) - (A - 1) * cw - sa;
        }
    }
    c[0] = b0 / a0; c[1] = b1 / a0; c[2] = b2 / a0; c[3] = a1 / a0; c[4] = a2 / a0;
}

/* |H(e^jw)| of one biquad. */
static double mag(const double c[5], double w) {
    double cr = cos(w), ci = -sin(w), c2r = cos(2 * w), c2i = -sin(2 * w);
    double nr = c[0] + c[1] * cr + c[2] * c2r, ni = c[1] * ci + c[2] * c2i;
    double dr = 1.0 + c[3] * cr + c[4] * c2r, di = c[3] * ci + c[4] * c2i;
    return sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
}

static void rebuild_locked(void) {
    eq_coefs_t nc;
    memset(&nc, 0, sizeof(nc));
    double cs[EQ_BANDS][5];
    double fs = g_rate > 0 ? (double)g_rate : 48000.0;
    for (int b = 0; b < EQ_BANDS; ++b)
        if (g_db[b] != 0) design(b, (double)g_db[b], fs, cs[nc.nact++]);
    if (nc.nact > 0) {
        /* Peak of the combined response over 20 Hz..min(20 kHz, 0.45 fs). */
        double peak = 1.0, top = clampd(0.45 * fs, 1000.0, 20000.0);
        for (int i = 0; i < 96; ++i) {
            double f = 20.0 * pow(top / 20.0, i / 95.0), w = 2.0 * M_PI * f / fs, m = 1.0;
            for (int k = 0; k < nc.nact; ++k) m *= mag(cs[k], w);
            if (m > peak) peak = m;
        }
        double pre = 1.0 / peak;   /* headroom: folded into the first stage's zeros */
        for (int k = 0; k < nc.nact; ++k) {
            double g = (k == 0) ? pre : 1.0;
            nc.bq[k] = (biquad_t){(float)(cs[k][0] * g), (float)(cs[k][1] * g), (float)(cs[k][2] * g),
                                  (float)cs[k][3], (float)cs[k][4]};
        }
    }
    g_pending = nc;
    g_has_pending = 1;
}

void eq_configure(unsigned sample_rate, unsigned channels) {
    pthread_mutex_lock(&g_mx);
    if (sample_rate > 0) g_rate = sample_rate;
    if (channels > 0) g_ch = channels > EQ_MAX_CH ? EQ_MAX_CH : channels;
    rebuild_locked();
    pthread_mutex_unlock(&g_mx);
}

void eq_set(const int db[EQ_BANDS]) {
    pthread_mutex_lock(&g_mx);
    for (int b = 0; b < EQ_BANDS; ++b) {
        int v = db[b];
        g_db[b] = v < -EQ_MAX_DB ? -EQ_MAX_DB : (v > EQ_MAX_DB ? EQ_MAX_DB : v);
    }
    rebuild_locked();
    pthread_mutex_unlock(&g_mx);
}

void eq_get(int db[EQ_BANDS]) {
    pthread_mutex_lock(&g_mx);
    memcpy(db, g_db, sizeof(g_db));
    pthread_mutex_unlock(&g_mx);
}

int eq_active(void) {
    int db[EQ_BANDS];
    eq_get(db);
    return db[0] || db[1] || db[2];
}

void eq_process(void *user, float *frames, unsigned long long frame_count) {
    (void)user;
    if (g_has_pending && pthread_mutex_trylock(&g_mx) == 0) {
        int was_bypass = (g_cur.nact == 0);
        g_cur = g_pending;
        g_proc_ch = g_ch;
        g_has_pending = 0;
        pthread_mutex_unlock(&g_mx);
        if (was_bypass) memset(g_z, 0, sizeof(g_z));   /* no stale state from an older setting */
    }
    const int nact = g_cur.nact;
    if (nact == 0 || !frames) return;   /* bypass: untouched samples */
    const unsigned ch = g_proc_ch;
    for (int k = 0; k < nact; ++k) {
        const biquad_t q = g_cur.bq[k];
        for (unsigned c = 0; c < ch; ++c) {
            float z1 = g_z[k][c][0], z2 = g_z[k][c][1];
            float *p = frames + c;
            for (unsigned long long n = 0; n < frame_count; ++n, p += ch) {
                float x = *p, y = q.b0 * x + z1;
                z1 = q.b1 * x - q.a1 * y + z2;
                z2 = q.b2 * x - q.a2 * y;
                *p = y;
            }
            if (!isfinite(z1) || !isfinite(z2)) z1 = z2 = 0.0f;   /* never latch a NaN */
            g_z[k][c][0] = z1; g_z[k][c][1] = z2;
        }
    }
    float *p = frames;
    for (unsigned long long n = 0, total = frame_count * ch; n < total; ++n, ++p)
        *p = *p > 1.0f ? 1.0f : (*p < -1.0f ? -1.0f : *p);
}
