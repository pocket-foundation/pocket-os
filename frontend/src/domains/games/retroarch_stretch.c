/* SPDX-License-Identifier: AGPL-3.0-only */
/* Longer sound for a game that is too slow, at the same pitch (retroarch_stretch.h). */
#include "domains/games/retroarch_stretch.h"

#include <math.h>
#include <string.h>

#define FITS 0.6   /* how alike two places must be when there is time to wait for a better one */

void ra_stretch_reset(ra_stretch_t *s) { s->have = 0; }

static int mono(const int16_t *p) { return (p[0] + p[1]) >> 1; }

/* The step back whose sound is most like the one at x (every second frame is enough). */
static size_t best_step(const int16_t *x, size_t from, double *how) {
    size_t best = from;
    double top = -2.0, ex = 0;
    for (size_t i = 0; i < RA_STRETCH_FADE; i += 2) { double v = mono(x + i * 2); ex += v * v; }
    for (size_t d = from; d <= RA_STRETCH_MAX; d += 2) {
        const int16_t *y = x - d * 2;
        int64_t c = 0, ey = 0;
        for (size_t i = 0; i < RA_STRETCH_FADE; i += 2) {
            int a = mono(x + i * 2), b = mono(y + i * 2);
            c += (int64_t)a * b; ey += (int64_t)b * b;
        }
        double quiet = 128.0 * 16 * 16;   /* silence fits silence */
        double v = ((double)c + quiet) / sqrt((ex + quiet) * ((double)ey + quiet));
        if (v > top) { top = v; best = d; }
    }
    *how = top;
    return best;
}

size_t ra_stretch_run(ra_stretch_t *s, const int16_t *in, size_t n, int need, int16_t *out) {
    if (n > RA_STRETCH_IN) n = RA_STRETCH_IN;
    int16_t *x = s->buf + RA_STRETCH_HIST * 2;
    memcpy(x, in, n * 4);
    size_t step = 0;
    if (need && n >= RA_STRETCH_FADE && s->have >= RA_STRETCH_MAX) {
        double how;
        step = best_step(x, need < 2 ? RA_STRETCH_MIN : RA_STRETCH_FAR, &how);
        if (need < 2 && how < FITS) step = 0;
    }
    if (step) {
        const int16_t *y = x - step * 2;
        for (int i = 0; i < RA_STRETCH_FADE * 2; ++i) {
            int w = i / 2 + 1;
            out[i] = (int16_t)((x[i] * (RA_STRETCH_FADE - w) + y[i] * w) / RA_STRETCH_FADE);
        }
        memcpy(out + RA_STRETCH_FADE * 2, y + RA_STRETCH_FADE * 2, (n + step - RA_STRETCH_FADE) * 4);
    } else {
        memcpy(out, x, n * 4);
    }
    memmove(s->buf, s->buf + n * 2, RA_STRETCH_HIST * 4);
    s->have = s->have + n > RA_STRETCH_HIST ? RA_STRETCH_HIST : s->have + n;
    return n + step;
}
