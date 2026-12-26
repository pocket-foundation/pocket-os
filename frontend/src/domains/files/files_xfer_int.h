/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Transfer worker internals shared by files_xfer.c (job, thread, status) and
 * files_xfer_ops.c (the recursive copy / move / delete). */
#include <SDL.h>
#include <sys/stat.h>
#include "domains/files/files_xfer.h"

#define XF_PATH  1024
#define XF_BUF   (256 * 1024)

typedef struct {
    SDL_mutex  *mu;
    SDL_cond   *cv;
    SDL_Thread *th;
    xf_status_t st;            /* guarded by mu */
    int         cancel;        /* guarded by mu */
    int         policy;        /* -1 ask, else xf_choice_t chosen with "apply to all" */
    int         answer;        /* -1 while the dialog is up */
    char        src_dir[XF_PATH], dst_dir[XF_PATH];
    char      (*names)[XF_NAME];
    int         n;
    char        err_name[XF_MAX_ERR][XF_NAME];
    const char *err_why[XF_MAX_ERR];
    char       *buf;
    long long   cluster;       /* destination allocation unit (low-space check) */
    int         wrote;         /* something was written: sync() at the end */
    Uint32      tick_t;
    long long   tick_b;
    char        srv[16];       /* XF_GET / XF_PUT: saved server id */
} xf_job_t;

/* files_xfer.c: worker-side helpers (lock internally). */
int  xf_cancelled(xf_job_t *j);
void xf_progress(xf_job_t *j, long long bytes, int files, const char *cur);
void xf_err(xf_job_t *j, const char *path, const char *why);
xf_choice_t xf_ask(xf_job_t *j, const char *name, int is_dir);

/* files_xfer_net.c: runs an XF_GET / XF_PUT job through pocket-netfs. */
void xf_net_run(xf_job_t *j);

/* files_xfer_ops.c */
void xf_join(char *o, size_t c, const char *a, const char *b);
const char *xf_errno_why(int e);
/* Count files and bytes below path (lstat, symlinks are not followed). */
void xf_plan(xf_job_t *j, const char *path, int count_bytes);
/* Copy src -> dst (dst does not exist, or is a folder to merge into).
 * move: delete each source file once its copy is verified. Returns errors. */
int  xf_copy_tree(xf_job_t *j, const char *src, const char *dst, int move);
/* Same-filesystem move: rename(2), merging folders when replace is set. */
int  xf_move_same(xf_job_t *j, const char *src, const char *dst, int replace);
int  xf_delete_tree(xf_job_t *j, const char *path);
/* "name (2).ext" style free name for "keep both". 0 ok. */
int  xf_free_name(const char *dir, const char *name, int is_dir, char *out, size_t cap);
