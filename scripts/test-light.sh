#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of the brightness slider (core/light.c): from 50 % up only the backlight, below only the picture; every step is
# darker than the one before; nobody's brightness changes with the update from 1.0.2, and going back gives the old value.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
cat > "$D/t.c" <<'C'
#include "core/light.h"
#include <stdio.h>
#include <stdlib.h>
static int bad;
#define OK(c, ...) do { if (!(c)) { bad = 1; printf("FAIL  " __VA_ARGS__); puts(""); } } while (0)
static int old_raw(int p) { return 16 + ((p - 10) * 239 + 45) / 90; }
static double lum(light_t l) { return l.raw * l.top; }
int main(void) {
    double was = 0;
    for (int p = 10; p <= 100; p += 5) {
        light_t l = light_at(p, 100), d = light_at(p, 20);
        printf("%3d %%: backlight %3d, white %3d %%, curve %3d   dimmed: %3d, %3d %%\n", p, l.raw, l.top, l.gamma, d.raw, d.top);
        OK(lum(l) > was, "%d %% is not brighter than the step below", p);
        OK(p >= 50 ? l.top == 100 && l.gamma == 100 : l.raw == 16 && l.top < 100, "%d %%: the wrong half", p);
        OK(lum(d) < lum(l) && d.top >= 8, "%d %%: dimming can't be seen", p);
        was = lum(l);
    }
    OK(light_at(50, 100).raw == 16 && light_at(100, 100).raw == 255, "the ends of the backlight");
    OK(light_at(30, 0).raw == 0 && light_at(80, 0).raw == 0, "0 is dark");
    for (int p = 10; p <= 100; p += 10) {
        int n = light_from_old(p), r = light_at(n, 100).raw, o = old_raw(p);
        OK(n >= 50 && abs(r - o) <= o * 16 / 100 + 1, "old %d %% (%d) becomes %d %% (%d)", p, o, n, r);
        OK(light_from_old(light_to_old(n)) == n, "%d %% does not survive going back and forth", n);
    }
    for (int p = 10; p < 50; p += 10) OK(light_to_old(p) == 10, "night on an older system is its lowest");
    puts(bad ? "FAILED" : "ALL PASSED");
    return bad;
}
C
make -s -C frontend OBJDIR="$D/obj" "$D/obj/device/device.h"
cc -O2 -Wall -Wextra -std=c11 -Ifrontend/src -I"$D/obj/device" -o "$D/t" "$D/t.c" frontend/src/core/light.c -lm
"$D/t"
