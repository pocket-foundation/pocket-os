/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/photos/photos_worker.h"
#include "domains/photos/photos_cache.h"
#include "core/job1.h"
#include "core/open_request.h"
#include "folder_scan.h"

#include <dirent.h>
#include <stdio.h>

#include <stdlib.h>
#include <string.h>

#define CANVAS 0xFF0E0F11u   /* viewer matte: transparent pixels are flattened onto it */

static void thumb(phw_job_t *j, const char *path) {
    uint32_t *px = NULL;
    memset(&j->res, 0, sizeof(j->res));
    if (phc_load(path, j->tw, j->th, &px)) {
        j->res.px = px; j->res.w = j->tw; j->res.h = j->th;
        j->res.err = px ? PHD_OK : PHD_BAD;
        return;
    }
    phd_load(path, 1, j->tw, j->th, 0, 0, 0, CANVAS, &j->res);
    phc_save(path, j->tw, j->th, j->res.err == PHD_OK ? j->res.px : NULL);
}

/* A folder's tile: one readdir (names only, no stat), the first picture by
 * name becomes its cover. Hidden entries are skipped like in the listing. */
static void album(phw_job_t *j) {
    char first[256] = "";
    int n = 0, seen = 0;
    j->n_photos = j->n_dirs = 0;
    memset(&j->res, 0, sizeof(j->res));
    j->res.err = PHD_BAD;
    DIR *d = opendir(j->path);
    struct dirent *de;
    while (d && (de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        if (++seen > PH_ALBUM_SCAN) { n = -1; break; }
#ifdef DT_DIR
        if (de->d_type == DT_DIR) { j->n_dirs++; continue; }
#endif
        if (!open_is_photo(de->d_name)) continue;
        ++n;
        if (!first[0] || folder_name_cmp(de->d_name, first) < 0) snprintf(first, sizeof(first), "%s", de->d_name);
    }
    if (d) closedir(d);
    j->n_photos = n;
    char p[PH_MAX_P];
    if (first[0] && snprintf(p, sizeof(p), "%s/%s", j->path, first) < (int)sizeof(p)) thumb(j, p);
}

static void run(void *job) {
    phw_job_t *j = job;
    if (j->kind == PHW_THUMB) thumb(j, j->path);
    else if (j->kind == PHW_ALBUM) album(j);
    else {
        phd_load(j->path, 0, 0, 0, PH_VIEW_MAX_W, PH_VIEW_MAX_H, PH_VIEW_MAX_PX, CANVAS, &j->res);
    }
}

static void drop(void *job) { free(((phw_job_t *)job)->res.px); }
static job1_t g_worker = {.name = "photos-decode", .stack = 1024 * 1024, .size = sizeof(phw_job_t), .run = run, .drop = drop};

int  phw_submit(const phw_job_t *job) { return job1_submit(&g_worker, job); }
int  phw_take(phw_job_t *out) { return job1_take(&g_worker, out); }
int  phw_idle(void) { return job1_idle(&g_worker); }
void phw_shutdown(void) { job1_stop(&g_worker); }   /* waits for a decode in flight (bounded by the size caps) */
