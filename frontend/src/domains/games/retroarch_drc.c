/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/games/retroarch_drc.h"

void ra_drc_reset(ra_drc_t *d) { d->fill = -1.0; d->pos = 0.0; d->prev[0] = d->prev[1] = 0; }

double ra_drc_ratio(ra_drc_t *d, double queued, double target, double skew) {
    d->fill = d->fill < 0 ? queued : d->fill + (queued - d->fill) * RA_DRC_SMOOTH;
    double dir = target > 0 ? 1.0 - d->fill / target : 0.0;
    if (dir > 1.0) dir = 1.0; else if (dir < -1.0) dir = -1.0;
    if (d->learn) {
        d->trim += RA_DRC_LEARN * dir;
        if (d->trim > RA_DRC_MAX) d->trim = RA_DRC_MAX; else if (d->trim < -RA_DRC_MAX) d->trim = -RA_DRC_MAX;
    }
    return skew * (1.0 + RA_DRC_MAX * dir + d->trim);
}

size_t ra_drc_run(ra_drc_t *d, const int16_t *in, size_t n, double ratio, int16_t *out, size_t cap, size_t *used) {
    double step = ratio > 0.5 ? 1.0 / ratio : 2.0;
    size_t o = 0, i = 0;
    for (; i < n; ++i) {
        int l = in[i * 2], r = in[i * 2 + 1];
        while (d->pos < 1.0) {   /* outputs between prev and this frame */
            if (o >= cap) { *used = i; return o; }
            out[o * 2]     = (int16_t)(d->prev[0] + (int)((double)(l - d->prev[0]) * d->pos));
            out[o * 2 + 1] = (int16_t)(d->prev[1] + (int)((double)(r - d->prev[1]) * d->pos));
            ++o;
            d->pos += step;
        }
        d->pos -= 1.0;
        d->prev[0] = (int16_t)l; d->prev[1] = (int16_t)r;
    }
    *used = i;
    return o;
}
