/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd contact debounce (see debounce.h). */
#include "debounce.h"

int db_level(debounce_t *d, int held, int down, int edge, long now) {
    if (down) { d->waiting = 0; return 1; }
    if (edge || (held && !d->waiting)) { d->waiting = 1; d->open_at = now; return 1; }   /* just opened, or a tap already over */
    if (d->waiting && now - d->open_at < DB_RELEASE_MS) return 1;
    d->waiting = 0;
    return 0;
}

long db_wait(const debounce_t *d, long now) {
    if (!d->waiting) return -1;
    long left = d->open_at + DB_RELEASE_MS - now;
    return left > 0 ? left : 0;
}
