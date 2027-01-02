#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Enlarging with even pixels (frontend/src/domains/games/retroarch_area.c): every panel pixel against the exact
# share of each picture pixel under it, for the sizes of the DS and some others.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
cat > "$D/t.c" <<'C'
#include "domains/games/retroarch_area.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static int bad;
static void size(int m, int n) {
    static uint32_t s[1024], t[1024], d[1025], o[1024];
    double worst = 0; int top = 1;
    for (int i = 0; i < m; ++i) { s[i] = (uint32_t)rand() & 0xFFFFFFu; t[i] = (uint32_t)rand(); }
    d[n] = 0x12345678u;
    ra_area_row(d, s, n, m);
    for (int x = 0; x < n; ++x) for (int c = 0; c < 24; c += 8) {
        double from = (double)x * m / n, to = (double)(x + 1) * m / n, sum = 0;
        for (int i = (int)from; i < m && i < to; ++i) sum += (s[i] >> c & 255) * (fmin(to, i + 1) - fmax(from, i));
        double off = fabs(sum / (to - from) - (d[x] >> c & 255));
        if (off > worst) worst = off;
        top &= d[x] >> 24 == 255;
    }
    ra_area_mix(o, s, t, m, 32);
    for (int i = 0; i < m; ++i) for (int c = 0; c < 24; c += 8) if (fabs((s[i] >> c & 255) * .75 + (t[i] >> c & 255) * .25 - (o[i] >> c & 255)) > 1.01) top = 0;
    int ok = worst < 2.1 && top && d[n] == 0x12345678u;
    printf("%s %d on %d: off by %.1f of 255 at most\n", ok ? "ok  " : "FAIL", m, n, worst);
    bad |= !ok;
}
int main(void) { size(256, 896); size(512, 896); size(192, 672); size(384, 672); size(240, 720); size(160, 768); size(256, 1024); size(320, 1001); puts(bad ? "FAILED" : "ALL PASSED"); return bad; }
C
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -Ifrontend/src "$D/t.c" frontend/src/domains/games/retroarch_area.c -o "$D/t" -lm
"$D/t"
