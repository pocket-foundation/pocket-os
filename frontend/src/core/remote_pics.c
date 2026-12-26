/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Remote pictures seam (core/remote_pics.h): the list, per-picture fetch
 * state, the fetch order and the cache trim. The ops (Files) do the work. */
#include "core/remote_pics.h"
#include "core/dev_mode.h"
#include "core/open_request.h"
#include "core/wake.h"

#include <SDL.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct { char name[256]; long long size, mtime; int state; char why[96]; } rp_item_t;

static rp_item_t g_it[RP_MAX];
static int g_n, g_on, g_pending, g_start, g_run = -1;
static char g_label[256];
static const rp_ops_t *g_ops;

static void cp(char *d, size_t c, const char *s) { snprintf(d, c, "%s", s ? s : ""); }

void rp_close(void) {
    if (!g_on) return;
    if (g_run >= 0 && g_ops->cancel) g_ops->cancel();
    g_run = -1;
    if (g_ops->end) g_ops->end();
    g_on = 0; g_pending = 0; g_n = 0;
}

void rp_begin(const rp_ops_t *ops, const char *label) {
    rp_close();
    g_ops = ops;
    g_on = 1; g_n = 0; g_run = -1; g_pending = 0;
    cp(g_label, sizeof(g_label), label);
}

int rp_add(const char *name, long long size, long long mtime) {
    if (!g_on || g_n >= RP_MAX) return -1;
    rp_item_t *e = &g_it[g_n++];
    memset(e, 0, sizeof(*e));
    cp(e->name, sizeof(e->name), name);
    e->size = size; e->mtime = mtime;
    return 0;
}

void rp_commit(int start) { g_pending = g_on; g_start = start < 0 || start >= g_n ? 0 : start; }

int rp_take(int *start) {
    if (!g_pending) return 0;
    g_pending = 0;
    if (start) *start = g_start;
    return g_n > 0;
}

int rp_active(void) { return g_on; }
int rp_count(void) { return g_on ? g_n : 0; }
static int ok_i(int i) { return g_on && i >= 0 && i < g_n; }
const char *rp_name(int i) { return ok_i(i) ? g_it[i].name : ""; }
long long rp_size(int i) { return ok_i(i) ? g_it[i].size : 0; }
long long rp_mtime(int i) { return ok_i(i) ? g_it[i].mtime : 0; }
const char *rp_label(void) { return g_label; }
int rp_state(int i) { return ok_i(i) ? g_it[i].state : RP_NONE; }
const char *rp_why(int i) { return ok_i(i) ? g_it[i].why : ""; }

int rp_path(int i, char *out, size_t cap) {
    if (!ok_i(i) || g_it[i].state != RP_READY || !g_ops->path) return -1;
    g_ops->path(g_it[i].name, out, cap);
    return out[0] ? 0 : -1;
}

static int far(int i, int cur, int keep) { return i < cur - keep || i > cur + keep; }

int rp_pump(int cur, int dir) {
    if (!g_on) return 0;
    int changed = 0;
    if (g_run >= 0) {
        int ok = 0;
        char why[96] = "";
        if (g_ops->poll(&ok, why, sizeof(why))) {
            rp_item_t *e = &g_it[g_run];
            e->state = ok ? RP_READY : RP_FAIL;
            cp(e->why, sizeof(e->why), ok ? "" : why);
            g_run = -1;
            changed = 1;
        }
    }
    if (cur < 0 || cur >= g_n) return changed;
    for (int i = 0; i < g_n; ++i) {   /* keep at most cur +- RP_KEEP on the card; a failure is retried on a later visit */
        if (!far(i, cur, RP_KEEP) || i == g_run) continue;
        if (g_it[i].state == RP_READY && g_ops->drop) g_ops->drop(g_it[i].name);
        if (g_it[i].state != RP_NONE) { g_it[i].state = RP_NONE; g_it[i].why[0] = '\0'; }
    }
    if (g_run >= 0) {
        if (!far(g_run, cur, 1)) return changed;
        g_ops->cancel();   /* stepped past a picture still arriving: the one on screen comes first */
        g_it[g_run].state = RP_NONE;
        g_run = -1;
    }
    int decided = g_it[cur].state == RP_READY || g_it[cur].state == RP_FAIL;
    int want[3] = {cur, cur + (dir < 0 ? -1 : 1), cur - (dir < 0 ? -1 : 1)};
    for (int k = 0; k < 3; ++k) {
        int i = want[k];
        if (k > 0 && !decided) break;   /* neighbours only after the picture on screen */
        if (i < 0 || i >= g_n || g_it[i].state != RP_NONE) continue;
        if (g_ops->start(g_it[i].name) == 0) { g_it[i].state = RP_FETCH; g_run = i; }
        else { g_it[i].state = RP_FAIL; cp(g_it[i].why, sizeof(g_it[i].why), "Something went wrong talking to the server"); }
        return 1;
    }
    return changed;
}

/* ---- snapshot fake: local pictures, fetches end on the next wake ---- */
static char g_fdir[1024], g_fname[256];
static int  g_fmode, g_fbusy;   /* mode: 0 normal, 1 loading, 2 fail the second picture */

static int fake_start(const char *name) { cp(g_fname, sizeof(g_fname), name); g_fbusy = 1; wake_ui(); return 0; }
static int fake_poll(int *ok, char *why, size_t cap) {
    if (!g_fbusy || g_fmode == 1) return 0;
    g_fbusy = 0;
    *ok = !(g_fmode == 2 && g_n > 1 && !strcmp(g_fname, g_it[1].name));
    cp(why, cap, *ok ? "" : "The server didn't answer in time");
    return 1;
}
static void fake_cancel(void) { g_fbusy = 0; }
static void fake_path(const char *name, char *out, size_t cap) { snprintf(out, cap, "%s/%s", g_fdir, name); }
static const rp_ops_t FAKE = {fake_start, fake_poll, fake_cancel, NULL, NULL, fake_path};

static int by_name(const void *a, const void *b) { return strcasecmp(((const rp_item_t *)a)->name, ((const rp_item_t *)b)->name); }

int rp_snapshot_begin(void) {
    const char *d = getenv("POCKETOS_SNAP_RPICS"), *m = getenv("POCKETOS_SNAP_RPICS_MODE");
    if (!dev_snapshot_active() || !d || !d[0]) return 0;
    DIR *dir = opendir(d);
    if (!dir) return 0;
    cp(g_fdir, sizeof(g_fdir), d);
    g_fmode = m && !strcmp(m, "loading") ? 1 : m && !strcmp(m, "fail") ? 2 : 0;
    g_fbusy = 0;
    const char *leaf = strrchr(d, '/');
    rp_begin(&FAKE, leaf && leaf[1] ? leaf + 1 : d);
    struct dirent *de;
    while ((de = readdir(dir)) != NULL)
        if (de->d_name[0] != '.' && open_is_photo(de->d_name)) rp_add(de->d_name, 0, 0);
    closedir(dir);
    qsort(g_it, (size_t)g_n, sizeof(g_it[0]), by_name);
    rp_commit(0);
    return 1;
}
