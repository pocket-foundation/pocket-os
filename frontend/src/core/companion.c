/* SPDX-License-Identifier: AGPL-3.0-only */
/* Small files shared with the web companion (companion.h). */
#define _POSIX_C_SOURCE 200809L
#include "core/companion.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "core/prefs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char      g_game[700];
static long long g_since;

static void places_path(char *out, size_t cap) {
    const char *root = getenv("POCKET_FILES_ROOT");
    snprintf(out, cap, "%.480s/.pocketos/places.tsv", root && root[0] ? root : "/mnt/SD1");
}

int companion_place(char kind, const char *path, time_t since, int *a, int *b) {
    char p[560], line[1200];
    int found = 0;
    places_path(p, sizeof(p));
    FILE *f = path && !dev_snapshot_active() ? fopen(p, "r") : NULL;
    size_t n = f ? strlen(path) : 0;
    while (f && fgets(line, sizeof(line), f)) {
        double x = 0, y = 0;
        long long when = 0;
        if (line[0] != kind || line[1] != '\t' || strncmp(line + 2, path, n) != 0 || line[2 + n] != '\t') continue;
        if (sscanf(line + 3 + n, "%lf\t%lf\t%lld", &x, &y, &when) != 3 || when <= (long long)since || x < 0 || y < 0 || x > 1e8 || y > 1e8) continue;
        *a = (int)x;
        *b = (int)y;
        found = 1;
    }
    if (f) fclose(f);
    return found;
}

void companion_places_clear(void) {
    char p[560];
    if (dev_snapshot_active()) return;
    places_path(p, sizeof(p));
    unlink(p);
}

void companion_tell_game(const char *folder, const char *rel) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    g_since = (long long)t.tv_sec;
    if (folder && rel) snprintf(g_game, sizeof(g_game), "%.60s\t%.600s", folder, rel);
    else g_game[0] = '\0';
    companion_tell();
}

void companion_tell(void) {
    static char was[800];
    char now[800];
    if (dev_snapshot_active()) return;
    int n = snprintf(now, sizeof(now), "pid\t%ld\nincognito\t%d\n", (long)getpid(), prefs_get()->incognito != 0);
    if (g_game[0]) snprintf(now + n, sizeof(now) - (size_t)n, "game\t%lld\t%s\n", g_since, g_game);
    if (strcmp(now, was) == 0) return;
    const char *p = getenv("POCKET_UI_STATE");
    if (fsx_write(p && p[0] ? p : "/tmp/pocket-ui.state", now, strlen(now), NULL, 0, 0) == 0) snprintf(was, sizeof(was), "%s", now);
}
