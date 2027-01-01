#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# The speed of games that draw with the GPU (frontend/src/core/vblank.c): a made-up game on a made-up 60 Hz
# panel. One turn a vblank, also when some turns bring no new picture; faster, and sound is thrown away (pops).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
cat > "$TMP/t.c" <<'C'
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include <SDL.h>
static double now_us = 1e6;
static int fake_now(struct timespec *t) { t->tv_sec = (time_t)(now_us / 1e6); t->tv_nsec = (long)((now_us - (double)t->tv_sec * 1e6) * 1e3); return 0; }
static void advance(double to);
static int fake_sleep(const struct timespec *t) { advance(now_us + (double)t->tv_sec * 1e6 + (double)t->tv_nsec / 1e3); return 0; }
#define clock_gettime(c, t) fake_now(t)
#define nanosleep(a, b) fake_sleep(a)
#include "core/vblank.c"
#include <stdio.h>
#define V (1e6 / 60.0)
static int pend, bad;            /* pictures waiting for their vblank */
static void advance(double to) {   /* every vblank shows one waiting picture */
    for (double v = (floor(now_us / V + 1e-6) + 1) * V; v <= to; v += V) { now_us = v; if (pend) { --pend; vblank_note(); } }
    if (to > now_us) now_us = to;
}
static void wait_left(int left) { while (pend > left) advance((floor(now_us / V + 1e-6) + 1) * V + 1); }
/* a turn costs us (+- 30 %), every gap-th has no new picture; a stall now and then; pages: pictures that may wait */
static void sim(const char *name, double us, int gap, int stall, int left, int early) {
    int sent = 0; unsigned r = 1; double t0 = 0; Uint64 i0 = 0; int turns = 0;
    vblank_pace(0);
    for (int i = 0; i < early; ++i) vblank_frame_begin(0);
    for (int i = 0; i < 300; ++i) { wait_left(0); vblank_frame_begin(0); ++pend; }
    for (int f = 0; f < 3600; ++f) {
        wait_left(left); vblank_frame_begin(sent); vblank_pace(1);
        if (f == 60) { t0 = now_us; i0 = vblank_index(); turns = 0; }
        ++turns; r = r * 1103515245u + 12345u;
        advance(now_us + us * (1 + .3 * ((int)((r >> 16) % 100) - 50) / 50.0) + (stall && f % stall == 0 ? 40000 : 0));
        sent = !(gap && f % gap == 0); if (sent) ++pend;
    }
    double s = (now_us - t0) / V, speed = turns / s * 100, idx = (double)(vblank_index() - i0) / s * 100;
    int ok = speed < 100.3 && speed > (stall ? 95 : 99.7) && idx > 99.5 && idx < 100.5;
    printf("%s %s: %.1f turns in 100 vblanks, clock %.1f\n", ok ? "ok  " : "FAIL", name, speed, idx);
    bad |= !ok;
}
int main(void) {
    sim("counted ahead before the first picture", 8000, 7, 0, 1, 50);
    sim("every picture new", 8000, 0, 0, 1, 0);
    sim("one in 7 without a picture", 8000, 7, 0, 1, 0);
    sim("one in 20, a page more", 9000, 20, 0, 2, 0);
    sim("every second one, a page more", 6000, 2, 0, 2, 0);
    sim("a stall now and then", 8000, 7, 200, 2, 0);
    sim("no picture waits (cores without the gpu)", 8000, 7, 0, 0, 0);
    return bad;
}
C
cc -std=c11 -O1 -Wall -Wextra -Werror -I"$ROOT/frontend/src" $(pkg-config --cflags sdl2) -o "$TMP/t" "$TMP/t.c" $(pkg-config --libs sdl2) -lm
"$TMP/t"
