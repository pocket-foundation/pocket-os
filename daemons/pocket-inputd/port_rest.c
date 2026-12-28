/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd power button and battery in a port (see port_rest.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "port_rest.h"
#include "device.h"
#include "port_levels.h"
#include "port_osd.h"
#include "port_side.h"
#include "port_sys.h"
#include "port_watchdog.h"
#include "rumble.h"

#include <fcntl.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define FB_BLANK "/sys/class/graphics/fb0/blank"
#define DISP_GET_OUTPUT_TYPE 0x09
#define DISP_DEVICE_SWITCH   0x0F
#define PANEL_OFF_MS 120000   /* as DE_OFF_MS of the UI: the panel's own power, ~1 s to bring back */

static int  g_on, g_fd = -1, g_dark, g_stopped, g_panel_off;
static long g_dark_at, g_stopped_at, g_rested;   /* ms */

/* ---- the port stands still ---- */

static void hold(void) {   /* stopped while the screen is off or the buttons are locked */
    int want = g_dark || port_side_locked();
    if (want == g_stopped) return;
    g_stopped = want;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    long ms = t.tv_sec * 1000L + t.tv_nsec / 1000000L;
    if (want) g_stopped_at = ms;
    else {   /* <run>/port-rest: seconds that don't count as play time (pocket-port-run) */
        char p[256], b[24];
        g_rested += ms - g_stopped_at;
        ps_touch("port-rest", 1);
        snprintf(b, sizeof(b), "%ld\n", g_rested / 1000);
        ps_put(ps_run("port-rest", p, sizeof(p)), b);
    }
    if (want) { rumble_stop(); port_levels_sound(0); port_watchdog_signal(SIGSTOP); }
    else { port_watchdog_signal(SIGCONT); port_levels_sound(1); }
}

/* ---- the screen ---- */

static long panel(int cmd, unsigned long a) {   /* the screen's output: asked, or switched (blocks about a second) */
    int fd = open("/dev/disp", O_RDWR | O_CLOEXEC);
    if (fd < 0) return -1;
    unsigned long arg[4] = {0, a, 0, 0};
    long rc = ioctl(fd, (unsigned long)cmd, arg);
    close(fd);
    return rc;
}

static void battery_show(long now);
static int g_batt_level;

static void dark(int on, long now) {
    if (on == g_dark) return;
    g_dark = on;
    fprintf(stderr, "pocket-inputd: port %s\n", on ? "stopped, screen off" : "goes on, screen on");
    if (on) {
        hold();
        port_osd_hide();
        port_levels_backlight(0);
        ps_put(FB_BLANK, "4\n");
        g_dark_at = now;
    } else {
        if (g_panel_off && panel(DISP_GET_OUTPUT_TYPE, 0) == 0) panel(DISP_DEVICE_SWITCH, 1);
        g_panel_off = 0;
        ps_put(FB_BLANK, "0\n");
    }
    port_side_cpu(on);
    if (!on) { hold(); port_levels_backlight(1); battery_show(now); }
    port_side_lights(on, g_batt_level);
}

/* ---- the power button ---- */

static int open_key(void) {
    for (int i = 0; i < 8; ++i) {
        char p[32];
        unsigned char bits[(KEY_MAX + 8) / 8] = {0};
        snprintf(p, sizeof(p), "/dev/input/event%d", i);
        int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) >= 0 && (bits[KEY_POWER / 8] & (1u << (KEY_POWER % 8)))) return fd;
        close(fd);
    }
    return -1;
}

void port_rest_key(int down, long now) { if (down) dark(!g_dark, now); }

void port_rest_read(long now) {
    struct input_event e;
    ssize_t n;
    while ((n = read(g_fd, &e, sizeof(e))) == (ssize_t)sizeof(e))
        if (e.type == EV_KEY && e.code == KEY_POWER && e.value != 2) port_rest_key(e.value, now);
    if (n == 0) { close(g_fd); g_fd = -1; }
}

/* ---- the battery ---- */

#define WARN_1 10
#define WARN_2 5
#define EMPTY  2
#define LOOK_MS  30000
#define EMPTY_MS 5000    /* three times in a row before it counts */
#define SAY_MS   3000

static int  g_warned, g_empty, g_pending;   /* the last step announced; how often at the end; to show when the screen is on */
static long g_look, g_end;

static void battery_show(long now) {
    if (!g_pending || g_dark) return;
    port_osd_show(OSD_BATTERY, g_pending, now);
    g_pending = 0;
}

static void battery_look(long now) {
    const char *dir = getenv("POCKET_BATTERY_DIR");   /* tests */
    char p[256], st[32];
    snprintf(p, sizeof(p), "%s/capacity", dir ? dir : DEV_BATTERY);
    int pct = ps_int(p, -1), first = g_warned < 0;
    snprintf(p, sizeof(p), "%s/status", dir ? dir : DEV_BATTERY);
    ps_word(p, st, sizeof(st));
    snprintf(p, sizeof(p), "%s/online", dir ? dir : DEV_USB_POWER);
    int plugged = !strcmp(st, "Charging") || !strcmp(st, "Full") || ps_int(p, 0) > 0;
    g_look = now + LOOK_MS;
    if (pct < 0 || plugged || pct >= WARN_1 + 3) { g_warned = 100; g_empty = 0; g_pending = 0; }
    int level = pct < 0 || plugged ? 0 : pct <= WARN_2 ? 2 : pct <= WARN_1 ? 1 : 0;
    if (level != g_batt_level) { g_batt_level = level; port_side_lights(g_dark, level); }
    if (!level) { if (first) g_warned = 100; return; }
    int step = level == 2 ? WARN_2 : WARN_1;
    if (first) g_warned = step;   /* the UI said this one before the port */
    else if (step < g_warned) { g_warned = step; g_pending = pct > EMPTY ? pct : EMPTY + 1; battery_show(now); }
    g_empty = pct <= EMPTY ? g_empty + 1 : 0;
    if (g_empty) g_look = now + EMPTY_MS;
    if (g_empty < 3 || g_end) return;
    fprintf(stderr, "pocket-inputd: battery empty (%d %%), the port is ended\n", pct);
    g_end = now + SAY_MS;
    g_pending = EMPTY;
    battery_show(now);
}

/* ---- all of it ---- */

void port_rest_active(int on, long now) {
    if (on == g_on) return;
    if (on) {
        g_on = 1;
        g_rested = 0;
        g_warned = -1; g_empty = 0; g_pending = 0; g_end = 0; g_batt_level = 0;
        g_look = now + 3000;
        g_fd = open_key();
        if (g_fd >= 0) ioctl(g_fd, EVIOCGRAB, 1);   /* ours: a port must not take it for a key of a keyboard */
        return;
    }
    dark(0, now);
    if (g_stopped) { g_stopped = 0; port_watchdog_signal(SIGCONT); }
    if (g_fd >= 0) close(g_fd);
    g_fd = -1;
    g_on = 0;
}

int port_rest_fd(void) { return g_fd; }
int port_rest_dark(void) { return g_dark; }
int port_rest_quiet(void) { return g_on && (g_dark || port_side_locked()); }

long port_rest_tick(long now) {
    if (!g_on) return -1;
    hold();   /* the side switch may have moved */
    if (g_end && now >= g_end) { g_end = now + 60000; dark(0, now); port_watchdog_quit("battery empty"); }
    if (now >= g_look) battery_look(now);
    long wait = g_look - now;
    if (g_end && g_end - now < wait) wait = g_end - now;
    if (g_dark && !g_panel_off) {
        long left = g_dark_at + PANEL_OFF_MS - now;
        if (left <= 0) { g_panel_off = 1; if (panel(DISP_GET_OUTPUT_TYPE, 0) == 1) panel(DISP_DEVICE_SWITCH, 0); }
        else if (left < wait) wait = left;
    }
    return wait > 0 ? wait : 0;
}
