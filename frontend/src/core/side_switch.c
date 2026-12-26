/* SPDX-License-Identifier: AGPL-3.0-only */
/* Side switch level from pocket-inputd (core/side_switch.h). */
#define _POSIX_C_SOURCE 200809L
#include "core/side_switch.h"
#include "core/dev_mode.h"
#include "core/prefs.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __linux__
#include <sys/inotify.h>
#endif
#include <unistd.h>

static int    g_fd = -2;        /* inotify fd: -2 not opened, -1 none (stat), -3 snapshot */
static int    g_raw = -1, g_sim = -1;
static int    g_last_on = -1;   /* on/off last reported by side_switch_poll */
static int    g_dirty = 1;      /* re-read the file */
static Uint32 g_next_stat;

static const char *run_dir(void) {
    const char *d = getenv("POCKET_RUN_DIR");
    return (d && d[0]) ? d : "/run/pocketos";
}

static void read_level(void) {
    char p[256], buf[8] = "";
    snprintf(p, sizeof(p), "%s/side-switch", run_dir());
    FILE *fp = fopen(p, "r");
    int v = -1;
    if (fp) {
        if (fgets(buf, sizeof(buf), fp) && (buf[0] == '0' || buf[0] == '1')) v = buf[0] - '0';
        fclose(fp);
    }
    if (v != g_raw) fprintf(stderr, "[PocketOS] side switch: raw level %d\n", v);
    g_raw = v;
}

static void drain(void) {
#ifdef __linux__
    char buf[512] __attribute__((aligned(__alignof__(struct inotify_event))));
    ssize_t n;
    while ((n = read(g_fd, buf, sizeof(buf))) > 0) {
        for (char *p = buf; p < buf + n;) {
            const struct inotify_event *ev = (const struct inotify_event *)p;
            if (ev->len && strcmp(ev->name, "side-switch") == 0) g_dirty = 1;
            p += sizeof(*ev) + ev->len;
        }
    }
#endif
}

int side_switch_poll(void) {
    if (g_fd == -2 && dev_snapshot_active()) {   /* snapshots: simulated level only; POCKETOS_SIDE=1 starts it at on */
        const char *e = getenv("POCKETOS_SIDE");
        g_fd = -3;
        if (e && (e[0] == '0' || e[0] == '1')) g_sim = e[0] - '0';
    }
    if (g_fd == -3) g_dirty = 0;
    else if (g_fd == -2) {
#ifndef __linux__
        g_fd = -1;   /* desktop preview (macOS): stat once a second */
#else
        g_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        if (g_fd >= 0 && inotify_add_watch(g_fd, run_dir(), IN_MOVED_TO | IN_CLOSE_WRITE | IN_DELETE) < 0) {
            close(g_fd);
            g_fd = -1;
        }
#endif
    }
    if (g_fd >= 0) drain();
    else if (g_fd == -1 && SDL_GetTicks() >= g_next_stat) { g_dirty = 1; g_next_stat = SDL_GetTicks() + 1000u; }
    if (g_dirty) { g_dirty = 0; read_level(); }
    int on = side_switch_on();
    if (on == g_last_on) return 0;
    g_last_on = on;
    return 1;
}

int side_switch_raw(void) { return g_sim >= 0 ? g_sim : g_raw; }

int side_switch_on(void) {
    int raw = side_switch_raw();
    if (raw < 0) return 0;
    return (raw == 1) != (prefs_get()->side_invert != 0);   /* raw 1 = on (2026-12-06: the untouched switch read 0) */
}

void side_switch_sim_toggle(void) {
    int raw = side_switch_raw();
    g_sim = raw == 1 ? 0 : 1;   /* unknown (off) -> 1 = on */
}

const char *side_switch_fn_label(int fn) {
    static const char *const L[SIDE_FN_COUNT] = {
        "Silent", "Lock buttons", "Do not disturb", "Performance", "Lights", "Silent + lights off", "Off"};
    return L[(fn >= 0 && fn < SIDE_FN_COUNT) ? fn : 0];
}
