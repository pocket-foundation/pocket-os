/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd run-dir flags (see run_watch.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "run_watch.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *const k_names[RW_COUNT] = {"screen-off", "game-active", "port.pgid", "pad-test"};
static char g_dir[200];
static int  g_fd = -1;
static int  g_flag[RW_COUNT];

int run_watch_open(void) {
    const char *run = getenv("POCKET_RUN_DIR");
    snprintf(g_dir, sizeof(g_dir), "%s", (run && run[0]) ? run : "/run/pocketos");
    if (mkdir(g_dir, 0755) != 0 && errno != EEXIST)
        fprintf(stderr, "pocket-inputd: cannot create %s\n", g_dir);
    g_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (g_fd >= 0 && inotify_add_watch(g_fd, g_dir, IN_CREATE | IN_DELETE | IN_MOVED_TO | IN_MOVED_FROM) < 0) {
        close(g_fd);
        g_fd = -1;
    }
    if (g_fd < 0) fprintf(stderr, "pocket-inputd: no inotify on %s, checking it on the tick\n", g_dir);
    run_watch_refresh();
    return g_fd;
}

void run_watch_close(void) {
    if (g_fd >= 0) close(g_fd);
    g_fd = -1;
}

int run_watch_refresh(void) {
    if (g_fd >= 0) {
        char buf[1024];
        while (read(g_fd, buf, sizeof(buf)) > 0) {}
    }
    int changed = 0;
    for (int i = 0; i < RW_COUNT; ++i) {
        char p[256];
        struct stat st;
        snprintf(p, sizeof(p), "%s/%s", g_dir, k_names[i]);
        int v = stat(p, &st) == 0;
        if (v != g_flag[i]) {
            g_flag[i] = v;
            changed = 1;
            fprintf(stderr, "pocket-inputd: %s %s\n", k_names[i], v ? "set" : "cleared");
        }
    }
    return changed;
}

int run_watch_flag(int which) { return (which >= 0 && which < RW_COUNT) ? g_flag[which] : 0; }
int run_watch_fd(void) { return g_fd; }
