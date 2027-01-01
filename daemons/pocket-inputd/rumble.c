/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd rumble (see rumble.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "rumble.h"
#include "device.h"
#include "uinput_pad.h"

#include <fcntl.h>
#include <linux/uinput.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define PULSE_MS 40
#define LONGEST_MS 65535   /* an effect without a length ends too: nobody wants a motor that stays on */

static struct { int strength; long len, until; } g_fx[UINPUT_PAD_EFFECTS];   /* until: 0 = not playing */
static int  g_fd = -2, g_motor, g_phase;
static long g_next;
static int  g_held;

static void motor(int on) {
    if (on == g_motor) return;
    g_motor = on;
    const char *test = getenv("POCKET_RUMBLE");   /* tests: a file instead of the motor */
    if (g_fd == -2) g_fd = open(test ? test : DEV_RUMBLE, O_WRONLY | O_CLOEXEC);
    if (g_fd >= 0 && pwrite(g_fd, on ? "1" : "0", 1, 0) != 1) g_motor = 0;
}

/* 0..100. The big motor of a usual pad is felt more than the small one. */
static int strength(const struct ff_effect *e) {
    if (e->type != FF_RUMBLE) return 0;
    int a = e->u.rumble.strong_magnitude * 100 / 65535, b = e->u.rumble.weak_magnitude * 70 / 65535;
    return a > b ? a : b;
}

void rumble_event(int fd, unsigned short type, unsigned short code, int value, long now) {
    if (type == EV_UINPUT && code == UI_FF_UPLOAD) {
        struct uinput_ff_upload u;
        memset(&u, 0, sizeof(u));
        u.request_id = (unsigned)value;
        if (ioctl(fd, UI_BEGIN_FF_UPLOAD, &u) < 0) return;
        int id = u.effect.id;
        if (id >= 0 && id < UINPUT_PAD_EFFECTS) {
            g_fx[id].strength = strength(&u.effect);
            g_fx[id].len = u.effect.replay.length ? u.effect.replay.length : LONGEST_MS;
            if (g_fx[id].until) g_fx[id].until = now + g_fx[id].len;   /* changed while it plays */
        }
        u.retval = 0;
        ioctl(fd, UI_END_FF_UPLOAD, &u);
        g_next = now;
    } else if (type == EV_UINPUT && code == UI_FF_ERASE) {
        struct uinput_ff_erase u;
        memset(&u, 0, sizeof(u));
        u.request_id = (unsigned)value;
        if (ioctl(fd, UI_BEGIN_FF_ERASE, &u) < 0) return;
        if (u.effect_id < UINPUT_PAD_EFFECTS) g_fx[u.effect_id].until = 0;
        u.retval = 0;
        ioctl(fd, UI_END_FF_ERASE, &u);
        g_next = now;
    } else if (type == EV_FF && code < UINPUT_PAD_EFFECTS) {
        g_fx[code].until = value > 0 ? now + g_fx[code].len : 0;
        g_next = now;
    }
}

void rumble_hold(int on) { g_held = on; motor(on); }

long rumble_tick(long now) {
    if (g_held) return -1;
    int s = 0;
    long end = 0;
    for (int i = 0; i < UINPUT_PAD_EFFECTS; ++i) {
        if (!g_fx[i].until) continue;
        if (now >= g_fx[i].until) { g_fx[i].until = 0; continue; }
        if (g_fx[i].strength > s) s = g_fx[i].strength;
        if (!end || g_fx[i].until < end) end = g_fx[i].until;
    }
    if (!end) { motor(0); g_phase = 0; return -1; }
    int on_ms = s >= 60 ? PULSE_MS : s >= 30 ? 24 : s >= 4 ? 14 : 0;
    if (on_ms == 0 || on_ms == PULSE_MS) { motor(on_ms != 0); g_phase = 0; return end - now; }
    if (now >= g_next) {
        g_phase = !g_phase;
        motor(g_phase);
        g_next = now + (g_phase ? on_ms : PULSE_MS - on_ms);
    }
    return g_next - now < end - now ? g_next - now : end - now;
}

void rumble_stop(void) {
    g_held = 0;
    for (int i = 0; i < UINPUT_PAD_EFFECTS; ++i) g_fx[i].until = 0;
    motor(0);
}
