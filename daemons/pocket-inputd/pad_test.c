/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd: "Check the controls", the pipe to the page (see pad_test.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "pad_test.h"
#include "rumble.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define STICK_STEP    5      /* raw units: less is noise */
#define STICK_FAST_MS 8
#define STICK_REST_MS 50

static int  g_fd = -1;
static int  g_last[4];
static long g_moved;

int pad_test_on(void) { return g_fd >= 0; }
int pad_test_fd(void) { return g_fd; }

void pad_test_stop(void) {
    if (g_fd < 0) return;
    close(g_fd);
    g_fd = -1;
    rumble_hold(0);
    fprintf(stderr, "pocket-inputd: control check closed\n");
}

static void say(const char *fmt, ...) {
    char b[80];
    va_list ap;
    if (g_fd < 0) return;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    if (n > 0 && write(g_fd, b, (size_t)n) < 0 && errno == EPIPE) pad_test_stop();   /* full: that line is lost, the page is asleep */
}

void pad_test_check(int wanted, long now) {
    if (!wanted) { pad_test_stop(); return; }
    if (g_fd >= 0) return;
    const char *run = getenv("POCKET_RUN_DIR");
    char p[256];
    snprintf(p, sizeof(p), "%s/pad-test", run && run[0] ? run : "/run/pocketos");
    g_fd = open(p, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (g_fd < 0) { unlink(p); return; }   /* nobody reads it: left by a UI that died */
    for (int i = 0; i < 4; ++i) g_last[i] = -10000;
    g_moved = now;
    fprintf(stderr, "pocket-inputd: control check open\n");
}

void pad_test_held(const char *name) { say("h %s\n", name); }
void pad_test_side(int raw) { say("w %d\n", raw ? 1 : 0); }

void pad_test_button(const char *name, int pressed) {
    say("%c %s\n", pressed ? 'd' : 'u', name);
    if (!strcmp(name, "l3") || !strcmp(name, "r3")) rumble_hold(g_fd >= 0 && pressed);   /* "Do you feel it buzz?" */
}

void pad_test_sticks(int lx, int ly, int rx, int ry, long now) {
    const int v[4] = {lx, ly, rx, ry};
    int far = 0;
    for (int i = 0; i < 4; ++i) far |= abs(v[i] - g_last[i]) >= STICK_STEP;
    if (!far) return;
    memcpy(g_last, v, sizeof(g_last));
    g_moved = now;
    say("s %d %d %d %d\n", lx, ly, rx, ry);
}

long pad_test_stick_ms(long now) { return now - g_moved < 1500 ? STICK_FAST_MS : STICK_REST_MS; }
