/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The Photos decoder thread (core/job1.h): one job at a time, no queue. The main thread
 * submits when the worker is idle and takes the result after the completion
 * SDL user event wakes the main loop (no polling, no busy-wait). */
#include "domains/photos/photos_decode.h"
#include "domains/photos/photos_priv.h"

enum { PHW_THUMB = 1, PHW_VIEW = 2, PHW_ALBUM = 3 };   /* album: a folder's first picture and its counts */

typedef struct {
    int          kind;
    int          idx;       /* entry index the job is for */
    unsigned     gen;       /* ph_gen at submit time */
    int          slot;      /* PHW_VIEW: 0 = current, 1 = preload */
    int          tw, th;    /* thumb size wanted (the cell of the interface in use) */
    int          n_photos, n_dirs;   /* PHW_ALBUM result (n_photos -1: too many entries to count) */
    char         path[PH_MAX_P];
    phd_result_t res;
} phw_job_t;

int  phw_submit(const phw_job_t *job);  /* 0 accepted (starts the thread lazily), -1 busy */
int  phw_take(phw_job_t *out);          /* 1 = finished job copied out (owns res.px) */
int  phw_idle(void);                    /* nothing running and nothing left to take */
void phw_shutdown(void);
