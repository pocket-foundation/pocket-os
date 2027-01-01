#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# The even beat of heavy 30 and 20 fps games (frontend/src/domains/games/retroarch_even.c): a made-up
# game on a made-up 60 Hz panel; every picture must stay equally long, and 60 fps games stay as they are.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
cat > "$TMP/t.c" <<'C'
#include "domains/games/retroarch_even.h"
#include <stdio.h>
#define V 16667.0
static int bad, trip;   /* trip: every so many frames two pictures come in a row and the next one late */
/* a picture costs pic us (+- jit), an empty frame 2 ms, one picture every gap frames */
static void sim(const char *name, double pic_us, int gap, double jit, int want_turn, int want_stay) {
    ra_even_t e; ra_even_reset(&e);
    double t = 0; long last = -1, shown = -1; int f = 0, frames = 0, uneven = 0, pics = 0, turns = 0; unsigned r = 1;
    while (t < 20e6) {
        long v = (long)(t / V); int due = (int)(v - last); if (due > 4) due = 4;
        last = v;
        int k = due > 0 ? ra_even_turn(&e, due) : -1;
        if (k < 0) { t = (double)(v + 1) * V; continue; }
        int pic, any = 0, ran = 0; turns += k > 0;
        do {
            int k60 = trip ? f % trip : 99;   /* "S S . . . S" in the middle of ". S . S" */
            pic = k60 < 6 ? k60 == 1 || k60 == 2 || k60 == 4 : f % gap == gap - 1; ++f; r = r * 1103515245u + 12345u;
            double c = pic ? pic_us * (1 + jit * ((int)((r >> 16) % 100) - 50) / 50.0) : 2000;
            t += c; ra_even_ran(&e, pic, c, V); ++frames; any |= pic;
        } while (++ran < k);
        if (any) { long at = (long)(t / V) + 1; if (t > 3e6) { ++pics; uneven += at - shown != gap; } shown = at; }
    }
    int speed = (int)(frames * V / t * 100 + .5), ok = speed >= 99 && (trip || uneven * 50 <= pics) && (turns > 0) == want_turn && ra_even_stay(&e) == want_stay;
    printf("%s %s: speed %d %%, %d of %d pictures uneven\n", ok ? "ok  " : "FAIL", name, speed, uneven, pics);
    bad |= !ok;
}
int main(void) {
    sim("30 fps, heavy", 22000, 2, .05, 1, 2);
    sim("30 fps, heavy and uneven", 22000, 2, .25, 1, 2);
    sim("20 fps, heavy", 40000, 3, .1, 1, 3);
    sim("30 fps, light", 7000, 2, .1, 0, 2);
    sim("60 fps", 12000, 1, .1, 0, 0);
    trip = 60;
    sim("30 fps, heavy, with stumbles", 20500, 2, .05, 1, 2);
    return bad;
}
C
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -I"$ROOT/frontend/src" "$TMP/t.c" "$ROOT/frontend/src/domains/games/retroarch_even.c" -o "$TMP/t"
"$TMP/t"
