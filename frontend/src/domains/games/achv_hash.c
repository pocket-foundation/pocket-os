/* SPDX-License-Identifier: AGPL-3.0-only */
/* The fingerprint of a game for retroachievements.org (achv_hash.h). */
#include "domains/games/achv_hash.h"
#include "domains/games/achv_chd.h"
#include "domains/games/cheat_psp_id.h"
#include "core/achv_net.h"
#include "core/fsx.h"
#include "core/job1.h"
#include "rc_hash.h"

#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t con; void *data; size_t size; char path[1024], hash[33]; } hjob_t;

/* A disc: .chd for every console, else PSP images (packed or not) by our own reader, the rest by the library's. */
typedef struct { void *h; char kind; } disc_t;   /* c = chd, p = PSP, d = the library's */
static _Thread_local rc_hash_cdreader_t g_std;
static _Thread_local uint32_t           g_con;

static void *disc_open(const char *path, uint32_t track, const rc_hash_iterator_t *it) {
    char kind = achv_chd_is(path) ? 'c' : g_con == RC_CONSOLE_PSP ? 'p' : 'd';
    disc_t *d = calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->kind = kind;
    if (kind == 'd') d->h = g_std.open_track_iterator(path, track, it);
    else if (kind == 'c') d->h = achv_chd_open(path, track);
    else if (track <= 1 || track >= RC_HASH_CDTRACK_FIRST_OF_SECOND_SESSION) d->h = psp_img_open(path);
    if (!d->h) { free(d); return NULL; }
    return d;
}
static size_t disc_read(void *p, uint32_t sector, void *buf, size_t n) {
    disc_t *d = p;
    if (d->kind == 'd') return g_std.read_sector(d->h, sector, buf, n);
    if (d->kind == 'c') return achv_chd_read(d->h, sector, buf, n);
    return psp_img_read(d->h, (uint64_t)sector * 2048, buf, n) ? n : 0;
}
static void disc_close(void *p) {
    disc_t *d = p;
    if (d->kind == 'd') g_std.close_track(d->h); else if (d->kind == 'c') achv_chd_close(d->h); else psp_img_close(d->h);
    free(d);
}
static uint32_t disc_first(void *p) { disc_t *d = p; return d->kind == 'd' ? g_std.first_track_sector(d->h) : d->kind == 'c' ? achv_chd_first(d->h) : 0; }

void achv_hash_file(uint32_t con, const char *path, const void *data, size_t size, char out[33]) {
    rc_hash_iterator_t it;
    rc_hash_initialize_iterator(&it, path, data, size);
    g_con = con;
    rc_hash_get_default_cdreader(&g_std);
    it.callbacks.cdreader = (rc_hash_cdreader_t){NULL, disc_read, disc_close, disc_first, disc_open};
    if (!rc_hash_generate(out, con, &it)) out[0] = '\0';
    rc_hash_destroy_iterator(&it);
}

static void run(void *p) {
    hjob_t *j = p;
    achv_hash_file(j->con, j->path, j->data, j->size, j->hash);
    free(j->data);
    j->data = NULL;
    achv_unsent_send();   /* first what the site does not know yet, or it would call it locked */
}
static void drop(void *p) { free(((hjob_t *)p)->data); }

static job1_t W = {.name = "achv-hash", .stack = 1 << 19, .size = sizeof(hjob_t), .run = run, .drop = drop};
static hjob_t g_next;     /* a game opened while the one before was still being read */
static int    g_waits;

int achv_hash_start(uint32_t con, const char *path, void *data, size_t size) {
    if (g_waits) free(g_next.data);
    memset(&g_next, 0, sizeof(g_next));
    g_next.con = con; g_next.data = data; g_next.size = size;
    str_copy(g_next.path, sizeof(g_next.path), path);
    job1_take(&W, NULL);
    g_waits = 0;
    if (job1_submit(&W, &g_next) == 0) return 0;
    if (job1_inflight(&W, NULL)) { g_waits = 1; return 0; }
    free(data);
    return -1;
}

int achv_hash_take(char out[33]) {
    static hjob_t j;
    if (!job1_take(&W, &j)) return 0;
    if (g_waits) { g_waits = 0; if (job1_submit(&W, &g_next) != 0) free(g_next.data); return 0; }   /* that was the other game */
    memcpy(out, j.hash, 33);
    return 1;
}
