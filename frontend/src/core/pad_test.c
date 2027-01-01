/* SPDX-License-Identifier: AGPL-3.0-only */
/* The pipe from pocket-inputd to "Check the controls" (core/pad_test.h). */
#define _POSIX_C_SOURCE 200809L
#include "core/pad_test.h"
#include "core/dev_mode.h"
#include "core/sys_hw.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int    g_fd = -1;
static char   g_path[256], g_buf[2048];
static size_t g_len;

int pad_test_active(void) { return g_fd >= 0; }
int pad_test_fd(void) { return g_fd; }

int pad_test_open(void) {
    if (g_fd >= 0) return 1;
    g_len = 0;
    g_path[0] = '\0';
    if (dev_snapshot_active()) {   /* tests: the same lines from a file */
        const char *f = getenv("POCKETOS_PADTEST");
        g_fd = f ? open(f, O_RDONLY | O_CLOEXEC) : -1;
        return g_fd >= 0;
    }
    if (!sys_hw_is_handheld()) return 0;
    const char *run = getenv("POCKET_RUN_DIR");
    char tmp[256];
    if (!run || !run[0]) run = "/run/pocketos";
    snprintf(tmp, sizeof(tmp), "%.200s/.pad-test", run);
    snprintf(g_path, sizeof(g_path), "%.200s/pad-test", run);
    unlink(tmp);
    unlink(g_path);
    if (mkfifo(tmp, 0600) != 0) return 0;
    g_fd = open(tmp, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (g_fd >= 0 && rename(tmp, g_path) == 0) return 1;   /* seen by pocket-inputd only once we read it */
    if (g_fd >= 0) close(g_fd);
    g_fd = -1;
    unlink(tmp);
    return 0;
}

void pad_test_close(void) {
    if (g_fd < 0) return;
    close(g_fd);
    g_fd = -1;
    if (g_path[0]) unlink(g_path);
}

static int parse(const char *l, pad_test_ev_t *e) {
    memset(e, 0, sizeof(*e));
    e->kind = l[0];
    if (!l[0] || l[1] != ' ') return 0;
    if (l[0] == 's') return sscanf(l + 2, "%d %d %d %d", &e->v[0], &e->v[1], &e->v[2], &e->v[3]) == 4;
    if (l[0] == 'w' || l[0] == '@') return sscanf(l + 2, "%d", &e->v[0]) == 1;
    return sscanf(l + 2, "%11s", e->name) == 1;
}

int pad_test_next(pad_test_ev_t *e) {
    while (g_fd >= 0) {
        char *nl = memchr(g_buf, '\n', g_len);
        if (nl) {
            *nl = '\0';
            int good = parse(g_buf, e);
            size_t used = (size_t)(nl - g_buf) + 1;
            memmove(g_buf, g_buf + used, g_len -= used);
            if (good) return 1;
            continue;
        }
        if (g_len == sizeof(g_buf)) g_len = 0;   /* no line is that long */
        ssize_t n = read(g_fd, g_buf + g_len, sizeof(g_buf) - g_len);
        if (n <= 0) return 0;
        g_len += (size_t)n;
    }
    return 0;
}
