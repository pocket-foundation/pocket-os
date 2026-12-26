/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd side switch (see side_switch.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "side_switch.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static side_emit_fn g_emit;
static int  g_committed = -1;   /* raw level last reported */
static int  g_seen = -1;        /* raw level last read */
static long g_due = -1;         /* commit time, -1 = nothing pending */

static void write_state(int raw) {
    const char *run = getenv("POCKET_RUN_DIR");
    char dir[200], tmp[240], path[240];
    snprintf(dir, sizeof(dir), "%s", (run && run[0]) ? run : "/run/pocketos");
    mkdir(dir, 0755);
    snprintf(tmp, sizeof(tmp), "%s/.side-switch.tmp", dir);
    snprintf(path, sizeof(path), "%s/side-switch", dir);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "%d\n", raw);
    fchmod(fileno(f), 0644);   /* readable by scripts that do not run as root */
    if (fclose(f) == 0) rename(tmp, path);
    else unlink(tmp);
}

static void commit(int raw) {
    g_committed = raw;
    fprintf(stderr, "pocket-inputd: side switch level %d\n", raw);
    write_state(raw);
    if (g_emit) g_emit(raw);
}

void side_switch_init(side_emit_fn emit) { g_emit = emit; }

void side_switch_level(int raw, long now_ms) {
    if (raw < 0) return;
    if (g_committed < 0) { g_seen = raw; commit(raw); return; }   /* first read: report at once */
    if (raw != g_seen) { g_seen = raw; g_due = now_ms + SIDE_DEBOUNCE_MS; }
    else if (raw == g_committed) g_due = -1;   /* bounced back before the deadline */
}

long side_switch_tick(long now_ms) {
    if (g_due < 0) return -1;
    if (now_ms < g_due) return g_due - now_ms;
    g_due = -1;
    if (g_seen != g_committed) commit(g_seen);
    return -1;
}

int side_switch_raw(void) { return g_committed; }
