/* SPDX-License-Identifier: AGPL-3.0-only */
/* Hidden frames per shown picture: catching up and fast forward (retroarch_plan.h). */
#include "domains/games/retroarch_plan.h"

#include <string.h>

#define FILL       0.90   /* part of the vblank time a turn may be planned to use */
#define MAX_HIDDEN 3      /* catching up: hidden frames per turn at most */
#define HEAVY      0.97   /* a drawn frame needs this much of a vblank: it cannot keep up */
#define LATE_RUN   4      /* late turns in a row = the game is too heavy, not a hiccup */
#define SPANS      3
#define UNEVEN     1.4    /* the heavy frames cost this much more than the average */
#define PAIR_FILL  0.95
#define LONGEST    50000.0   /* us: a stop for loading says nothing about the next frames */
#define SLOWER_BY  1.25   /* fewer pictures a second must buy at least this much speed */

void ra_plan_reset(ra_plan_t *p) { memset(p, 0, sizeof(*p)); }

/* Up quickly, down slowly: plan for the heavy frames of a scene, not the average. */
static void track(double *avg, double v) { *avg = *avg <= 0 ? v : *avg + (v - *avg) * (v > *avg ? 0.3 : 0.05); }

void ra_plan_cost(ra_plan_t *p, int n, double hidden_us, double shown_us, int even) {
    double each = (hidden_us + shown_us) / (n + 1);
    if (each > LONGEST) each = LONGEST;
    p->each_us = !even ? 0 : p->each_us > 0 ? p->each_us + (each - p->each_us) * 0.05 : each;
    track(&p->shown_us, shown_us);
    p->mean_us += (shown_us - p->mean_us) * (p->mean_us > 0 ? 0.03 : 1.0);
    if (n > 0) track(&p->hidden_us, hidden_us / n);
}
void ra_plan_draw(ra_plan_t *p, double draw_us) { track(&p->draw_us, draw_us); }

static double hidden_cost(const ra_plan_t *p) {
    double h = p->hidden_us > 0 ? p->hidden_us : p->shown_us * 0.6;   /* not measured yet: a guess that gets it tried */
    return h < 50 ? 50 : h;
}

/* Frames (hidden + the shown one) that fit in span vblanks, up to ff per vblank. */
static int fit(const ra_plan_t *p, int span, int ff, double period_us) {
    double left = period_us * (span - 1 + FILL) - p->shown_us - p->draw_us;
    int n = left > 0 ? 1 + (int)(left / hidden_cost(p)) : 1;
    if (ff > 1 && p->each_us > 0) {   /* one heavy frame, then empty ones: by the heavy one alone nothing would ever fit */
        n = (int)((period_us * (span - 1 + FILL) - p->draw_us) / (p->each_us < 50 ? 50 : p->each_us));
        if (n < 1) n = 1;
    }
    return n > ff * span ? ff * span : n;
}

static int fast(ra_plan_t *p, int ff, double period_us) {
    int best = 1, n = fit(p, 1, ff, period_us);
    double rate = n;
    for (int s = 2; s <= SPANS; ++s) {
        int m = fit(p, s, ff, period_us);
        double r = (double)m / s, need = s <= p->span ? 1.0 + (SLOWER_BY - 1.0) / 2 : SLOWER_BY;   /* no flapping */
        if (r >= rate * need) { best = s; n = m; rate = r; }
    }
    p->span = best;
    return n - 1;
}

/* Gpu cores. A 30 fps game has one heavy frame and then an empty one: the heavy one misses its vblank, and
 * waiting for the next one after each of them would play it at 75 %. Together they fit in two. */
int ra_plan_pair(const ra_plan_t *p, int due, double period_us) {
    double top = p->shown_us > p->hidden_us ? p->shown_us : p->hidden_us;
    return due > 1 && p->each_us > 0 && top > p->each_us * UNEVEN && p->each_us + p->draw_us < period_us * PAIR_FILL;
}

int ra_plan_hidden(ra_plan_t *p, int due, int ff, double period_us, int audio_low) {
    if (due > 1) { if (p->late < LATE_RUN) ++p->late; }
    else p->late = 0;
    if (ff > 1) { p->late = 0; return fast(p, ff, period_us); }
    p->span = 0;
    int owed = due - 1 > MAX_HIDDEN ? MAX_HIDDEN : due - 1;
    if (owed > 0 && p->late >= LATE_RUN && p->mean_us + p->draw_us > period_us * HEAVY) return owed;
    if (audio_low <= 0) return 0;
    for (int s = 1; s <= MAX_HIDDEN; ++s)   /* the shortest turn that gives the queue one frame more than it takes */
        if (fit(p, s, 2, period_us) > s) return s;
    return 0;
}
