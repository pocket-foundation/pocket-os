/* SPDX-License-Identifier: AGPL-3.0-only */
/* The curves of the start screen. */
#include "anim.h"

#include <math.h>

double seg(double t, double a, double b) { return t <= a ? 0 : t >= b ? 1 : (t - a) / (b - a); }
double ease(double v) { return v * v * (3 - 2 * v); }

double spring(double ms) {   /* mass 1, stiffness 500, damping 26 */
    if (ms <= 0) return 0;
    if (ms > 800) return 1;
    double t = ms / 1000.0, w0 = sqrt(500), z = 26 / (2 * w0), wd = w0 * sqrt(1 - z * z);
    return 1 - exp(-z * w0 * t) * (cos(wd * t) + (z * w0 / wd) * sin(wd * t));
}

uint32_t mix_rgb(uint32_t a, uint32_t b, double p) {
    if (p <= 0) return a;
    if (p >= 1) return b;
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        double va = (a >> sh) & 0xFF, vb = (b >> sh) & 0xFF;
        out |= (uint32_t)lround(va + (vb - va) * p) << sh;
    }
    return out;
}

double boot_exit_start(double t) { return t > T_LOOP ? t : T_LOOP; }
