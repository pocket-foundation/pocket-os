#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# How many frames fast forward runs per shown picture (frontend/src/domains/games/retroarch_plan.c): made-up
# games on a made-up 60 Hz panel reach the speed they can, also when the first hidden frames were slow.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
cat > "$TMP/t.c" <<'C'
#include "domains/games/retroarch_plan.h"
#include <stdio.h>
#define V 16667.0
static int bad;
/* A frame costs frame us, drawing the shown picture extra; knows: the core draws it two frames early, as the DS core does.
 * span: wanted vblanks per picture, 0 = any. slow: the first two turns cost that many times as much. queue: pictures wait in a queue, a turn starts when the last one ends. */
static void sim(const char *name, int ff, double frame, double extra, int knows, double slow, int queue, double want, int span) {
    ra_plan_t p; ra_plan_reset(&p);
    double t = 0, from = 0; long frames = 0, before = 0; int turns = 0;
    for (int i = 0; i < 60; ++i) { ra_plan_hidden(&p, 1, 1, V, 1); ra_plan_cost(&p, 0, 0, frame + extra, 0); ra_plan_draw(&p, 300); }
    p.queued = queue;
    while (t < 15e6) {
        int n = ra_plan_hidden(&p, 1, ff, V, -1), at = !knows ? 0 : n > 1 ? 2 : n;
        double k = n && turns < 2 ? slow : 1, sum = 0, last = frame + (at == 0 ? extra : 0);
        turns += n > 0;
        for (int u = n; u > 0; --u) { double one = (frame + (u == at ? extra : 0)) * k; sum += one; ra_plan_hid(&p, n, u, one); }
        ra_plan_cost(&p, n, sum, last, 0); ra_plan_draw(&p, 300);
        double took = sum + last + 300;
        t += queue && took > V ? took : ((long)((took - 1) / V) + 1) * V; frames += n + 1;
        if (!from && t > 5e6) { from = t; before = frames; }   /* five seconds to find its plan */
    }
    double speed = (double)(frames - before) / ((t - from) / V);
    int ok = speed >= want && speed <= ff + .15 * queue + .01 && (!span || p.span == span);
    printf("%s %s: %.2fx, wanted %.2fx, a picture every %d\n", ok ? "ok  " : "FAIL", name, speed, want, p.span);
    bad |= !ok;
}
int main(void) {
    sim("light game, 2x", 2, 3000, 2000, 0, 1, 0, 1.99, 0);
    sim("light game, 4x", 4, 2000, 2000, 0, 1, 0, 3.9, 0);
    sim("heavy game", 2, 7000, 4600, 0, 1, 0, 1.99, 0);
    sim("heavy game, slow start", 2, 7000, 4600, 0, 4, 0, 1.99, 0);
    sim("heavy game, very slow start", 3, 7000, 4600, 0, 8, 0, 1.9, 0);
    sim("core that draws ahead", 2, 7000, 4600, 1, 1, 0, 1.97, 0);
    sim("core that draws ahead, slow start", 2, 7000, 4600, 1, 4, 0, 1.97, 0);
    sim("queued, 2x only just: longer turns", 3, 7000, 4600, 1, 4, 1, 2.1, 3);
    sim("queued, 2x only just, set to 2x", 2, 7000, 4600, 1, 4, 1, 2.1, 3);
    sim("queued, 2x with room: short turns", 3, 6300, 4600, 1, 4, 1, 2.15, 2);
    sim("too heavy for 2x", 2, 10000, 4600, 1, 4, 0, 1.3, 0);
    sim("too heavy for any", 2, 18000, 4000, 0, 4, 0, 0.45, 0);
    return bad;
}
C
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -I"$ROOT/frontend/src" "$TMP/t.c" "$ROOT/frontend/src/domains/games/retroarch_plan.c" -o "$TMP/t"
"$TMP/t"
