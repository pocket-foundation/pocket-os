/* SPDX-License-Identifier: AGPL-3.0-only */
/* Hidden frames per shown picture: catching up and fast forward (retroarch_plan.h). */
#include "domains/games/retroarch_plan.h"

#include <string.h>

#define FILL       0.90   /* part of the vblank time a turn may be planned to use */
#define FILL_LONG  0.99   /* fast forward, over two or three vblanks: a late turn is not waited for */
#define QUEUED     0.06   /* more when the pictures wait in a queue: the next turn starts at once, whenever this one ends */
#define KEEP       0.03   /* the plan that runs now is kept until it is this much over: no flapping */
#define MAX_HIDDEN 3      /* catching up: hidden frames per turn at most */
#define HEAVY      0.97   /* a drawn frame needs this much of a vblank: it cannot keep up */
#define LATE_RUN   4      /* late turns in a row = the game is too heavy, not a hiccup */
#define SPANS      3
#define UNEVEN     1.4    /* the heavy frames cost this much more than the average */
#define PAIR_FILL  0.95
#define WARM_UP    4      /* fast forward: its first turns are slow, the core changes over */
#define UNKNOWN    0.6    /* of a drawn frame: what a hidden one costs before one has run */
#define LONGEST    50000.0   /* us: a stop for loading says nothing about the next frames */
#define THIN       1.03   /* a queued plan this little above the speed it stands for: a heavier moment falls below it */
#define THICK      1.07   /* back to the shorter turn from here on */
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
    if (p->turns > WARM_UP) p->seen_us += (shown_us - p->seen_us) * (p->seen_us > 0 ? 0.1 : 1.0);
    /* Places that did not run now. They were slow once (the first frames after a pause often are) and are
     * left out since: forget that and try again, or fast forward stays at 1x for good. */
    double like = n > 0 ? shown_us : shown_us * UNKNOWN;
    for (int k = 0; k < RA_PLAN_AT && p->span > 0; ++k)
        if (p->at_us[k] > like && (n == 0 || (n == 1) != (k == 0) || k > n)) p->at_us[k] += (like - p->at_us[k]) * (n ? 0.003 : 0.02);
}
void ra_plan_hid(ra_plan_t *p, int n, int until, double us) {
    if (p->turns > 0 && p->turns <= WARM_UP) return;
    double *at = &p->at_us[n == 1 ? 0 : until < RA_PLAN_AT ? until : RA_PLAN_AT - 1];
    if (us > LONGEST) us = LONGEST;
    *at += (us - *at) * (*at > 0 ? 0.1 : 1.0);
}
void ra_plan_draw(ra_plan_t *p, double draw_us) { track(&p->draw_us, draw_us); }

void ra_plan_load(ra_plan_t *p, double frame_us, int drawn, double period_us) {
    double v = frame_us + (drawn ? p->busy_us : 0);
    if (v > LONGEST) v = LONGEST;
    p->load_us += (v - p->load_us) * (p->load_us > 0 ? 0.05 : 1.0);
    p->heavy = p->load_us > period_us * (p->heavy ? 0.60 : 0.80);   /* no flapping */
}

/* n hidden frames together. Not n times an average: a core that knows when it is seen draws just one or two
 * of a turn (RA_ENVIRONMENT_UNTIL_SHOWN), and longer turns would look too dear to ever try. */
static double hidden_cost(const ra_plan_t *p, int n, double seen) {
    double sum = 0, guess = seen;   /* not measured yet: a guess that gets it tried */
    for (int k = 0; k < RA_PLAN_AT; ++k) if (p->at_us[k] > 0 && p->at_us[k] < guess) guess = p->at_us[k];
    if (guess >= seen && p->at_us[0] <= 0 && p->at_us[1] <= 0) guess = seen * UNKNOWN;
    for (int u = 1; u <= n; ++u) {
        double us = p->at_us[n == 1 ? 0 : u < RA_PLAN_AT ? u : RA_PLAN_AT - 1];
        sum += us > 0 ? us : guess;
    }
    return sum;
}

/* Frames (hidden + the shown one) that fit in span vblanks, up to ff per vblank. */
static int fit(const ra_plan_t *p, int span, int ff, double period_us) {
    double fill = ff == 1 || span == 1 ? FILL : FILL_LONG + (p->queued ? QUEUED : 0) + (span == p->span ? KEEP : 0);
    double room = period_us * (span - 1 + fill) - p->draw_us;
    int n = ff * span;
    if (ff > 1 && p->each_us > 0) {   /* one heavy frame, then empty ones: by the heavy one alone nothing would ever fit */
        int m = (int)((period_us * (span - 1 + FILL) - p->draw_us) / (p->each_us < 50 ? 50 : p->each_us));
        return m < 1 ? 1 : m < n ? m : n;
    }
    /* One vblank has to do for the heavy frames too; over more of them heavy and light ones even out. */
    double seen = ff > 1 && span > 1 && p->seen_us > 0 ? p->seen_us : p->shown_us;
    while (n > 1 && seen + hidden_cost(p, n - 1, seen) > room) --n;
    return n;
}

/* Vblanks of game per vblank of time when turns of n frames run one right after the other. */
static double real_speed(const ra_plan_t *p, int n, double period_us) {
    return n * period_us / (p->seen_us + hidden_cost(p, n - 1, p->seen_us) + p->draw_us);
}
/* The same speed with one vblank more a turn: drawing and copying happen less often, and that is the room a plan
 * without any needs. Returns the frames of that turn, or 0. */
static int roomier(const ra_plan_t *p, int span, int n, double period_us) {
    if (!p->queued || p->each_us > 0 || p->seen_us <= 0 || span < 2 || span >= SPANS || n <= span || n % span) return 0;
    int m = n / span * (span + 1);
    double now = real_speed(p, n, period_us) * span / n;
    return now < (p->span > span ? THICK : THIN) && real_speed(p, m, period_us) > real_speed(p, n, period_us) ? m : 0;
}

static int fast(ra_plan_t *p, int ff, double period_us) {
    int best = 1, n = fit(p, 1, ff, period_us);
    double rate = n;
    for (int s = 2; s <= SPANS; ++s) {
        int m = fit(p, s, ff, period_us);
        double r = (double)m / s, need = s <= p->span ? 1.0 + (SLOWER_BY - 1.0) / 2 : SLOWER_BY;   /* no flapping */
        if (r >= rate * need) { best = s; n = m; rate = r; }
    }
    int more = roomier(p, best, n, period_us);
    if (more) { ++best; n = more; }
    p->span = best;
    /* A 30 fps game: an even number of frames shows the same half of its pair each time, an odd one costs more. */
    if (p->queued && best > 1 && n > 2 && n % 2 && n < ff * best) ++n;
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
    if (ff > 1) { p->late = 0; if (p->turns <= WARM_UP) ++p->turns; return fast(p, ff, period_us); }
    p->span = p->turns = 0; p->seen_us = 0;
    int owed = due - 1 > MAX_HIDDEN ? MAX_HIDDEN : due - 1;
    if (owed > 0 && p->late >= LATE_RUN && p->mean_us + p->draw_us > period_us * HEAVY) return owed;
    if (audio_low <= 0) return 0;
    for (int s = 1; s <= MAX_HIDDEN; ++s)   /* the shortest turn that gives the queue one frame more than it takes */
        if (fit(p, s, 2, period_us) > s) return s;
    return 0;
}
