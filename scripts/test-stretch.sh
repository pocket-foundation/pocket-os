#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of the sound stretcher for slow games (frontend/src/domains/games/retroarch_stretch.c).
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
cat > "$D/t.c" <<'C'
#include "domains/games/retroarch_stretch.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define RATE 44100
static ra_stretch_t S;
static int16_t in[RATE * 20], out[RATE * 40 + 9999];
/* feeds sec seconds at speed, as the player does (queue target 2646); returns the frames out */
static size_t play(double sec, double speed, size_t batch, int *dry, int *steps) {
    size_t n = (size_t)(sec * RATE), o = 0; double q = 2646; *dry = *steps = 0;
    ra_stretch_reset(&S);
    for (size_t i = 0; i + batch <= n; i += batch) {
        q -= batch / speed; if (q < 0) { ++*dry; q = 0; }
        size_t w = ra_stretch_run(&S, in + i * 2, batch, q < 794 ? 2 : q < 1587 ? 1 : 0, out + o * 2);
        assert(w >= batch && w <= batch + RA_STRETCH_MAX);
        *steps += w != batch; o += w; q += (double)w;
    }
    return o;
}
int main(void) {
    int dry, st;
    for (int i = 0; i < RATE * 10; ++i) {
        double t = (double)i / RATE;
        in[i * 2] = in[i * 2 + 1] = (int16_t)(9000 * sin(2 * M_PI * 220 * t) + 5000 * sin(2 * M_PI * 331 * t));
    }
    size_t n = play(9, 1.0, 735, &dry, &st);
    assert(!st && !dry && !memcmp(in, out, n * 4)); puts("full speed: unchanged");
    for (int k = 0; k < 5; ++k) {
        double sp = (double[]){0.95, 0.9, 0.8, 0.65, 0.55}[k];
        n = play(9, sp, 735, &dry, &st);
        int jump = 0, big = 0, up = 0, up0 = 0; size_t m = 9 * RATE;
        for (size_t i = 1; i < n; ++i) { int d = abs(out[i * 2] - out[i * 2 - 2]); if (d > jump) jump = d; up += out[i * 2] >= 0 && out[i * 2 - 2] < 0; }
        for (size_t i = 1; i < m; ++i) { int d = abs(in[i * 2] - in[i * 2 - 2]); if (d > big) big = d; up0 += in[i * 2] >= 0 && in[i * 2 - 2] < 0; }
        double f = ((double)up / n) / ((double)up0 / m);
        printf("speed %.0f %%: dry %d, %d steps, %.2f x as long, largest jump %d (%d in the source), pitch %.3f\n", sp * 100, dry, st, (double)n / m, jump, big, f);
        assert(!dry && jump < big * 1.25 && fabs(f - 1) < 0.03);
    }
    srand(3);
    for (int k = 0; k < 20000; ++k) {   /* any batch size, noise at full scale */
        size_t b = (size_t)rand() % (RA_STRETCH_IN + 1); for (size_t i = 0; i < b * 2; ++i) in[i] = (int16_t)rand();
        size_t w = ra_stretch_run(&S, in, b, rand() % 3, out); assert(w >= b && w <= b + RA_STRETCH_MAX);
        if (k > 1500 && k % 10) k += 9;
    }
    puts("ok"); return 0;
}
C
${CC:-cc} -std=gnu11 -O1 -g -Wall -Wextra -fsanitize=undefined,bounds -fno-sanitize-recover=all -Ifrontend/src "$D/t.c" frontend/src/domains/games/retroarch_stretch.c -lm -o "$D/t"
"$D/t"
