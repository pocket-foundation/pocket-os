/* SPDX-License-Identifier: AGPL-3.0-only */
/* Heavy games that draw every second or third frame: an even beat (retroarch_even.h). */
#include "domains/games/retroarch_even.h"

#include <string.h>

#define STEADY   4      /* pictures in a row with the same gap */
#define GAP_MAX  3      /* 60 / 3 = 20 pictures a second */
#define HEAVY    0.85   /* of a vblank: a picture that may miss it */
#define LIGHT    0.60   /* fits easily: one frame a turn is even too, and answers the buttons sooner */
#define MISSES   6      /* that many uneven pictures in a row: another rhythm, not a stumble */
#define LONGEST  2.0    /* vblanks: a stop for loading says nothing about the next pictures */

void ra_even_reset(ra_even_t *e) { memset(e, 0, sizeof(*e)); }

void ra_even_ran(ra_even_t *e, int pic, double us, double period_us) {
    ++e->since;
    if (pic) {
        double v = us > period_us * LONGEST ? period_us * LONGEST : us;
        e->pic_us += (v - e->pic_us) * (e->pic_us <= 0 ? 1.0 : v > e->pic_us ? 0.3 : 0.05);
        if (e->since == e->gap) { e->miss = 0; if (e->same < STEADY) ++e->same; }
        else if (!e->on || ++e->miss > MISSES) { e->gap = e->since; e->same = e->miss = 0; }
        e->since = 0;
    } else if (e->since >= (e->on ? GAP_MAX * 2 : GAP_MAX)) e->same = 0;
    if (e->same == 0 || e->pic_us < period_us * LIGHT) e->on = 0;
    else if (!e->on && pic && e->same >= STEADY && e->gap >= 2 && e->gap <= GAP_MAX && e->pic_us > period_us * HEAVY) {
        e->on = 1; e->credit = 0;   /* a turn begins with the frame after a picture */
    }
}

int ra_even_turn(ra_even_t *e, int due) {
    if (!e->on) return 0;
    e->credit += due;
    if (e->credit > e->gap * 2) e->credit = e->gap * 2;   /* too slow: go on from here, no rush after it */
    if (e->credit < e->gap) return -1;
    e->credit -= e->gap;
    return e->gap;
}

int ra_even_stay(const ra_even_t *e) { return e->same >= STEADY && e->gap >= 2 && e->gap <= GAP_MAX ? e->gap : 0; }
