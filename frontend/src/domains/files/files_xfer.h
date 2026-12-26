/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Files transfer manager (REQ §12.3-12.5): copy / move / delete run on one
 * worker thread so the user keeps browsing. The UI polls xf_get() once per
 * frame (the main loop drops to 1 fps when idle, so progress costs nothing
 * extra). Same-filesystem moves are rename(2); cross-filesystem moves copy,
 * check the size, fsync, then delete the source. Copies sync once at the end.
 * In snapshot mode (dev_snapshot_active) the worker only reads: it plans and
 * then simulates progress, so screenshots never touch files.
 *
 * Folder size (info on a folder) is a second, read-only job: xf_size_*. */
#include <stddef.h>

#define XF_MAX_ERR   32
#define XF_NAME      256

/* XF_GET / XF_PUT: server -> card / card -> server through pocket-netfs
 * (files_xfer_net.c); the same panel, conflict dialog and results. */
typedef enum { XF_COPY = 0, XF_MOVE, XF_DELETE, XF_GET, XF_PUT } xf_op_t;
typedef enum { XS_IDLE = 0, XS_PLAN, XS_RUN, XS_ASK, XS_DONE } xf_state_t;
typedef enum { XC_SKIP = 0, XC_KEEP, XC_REPLACE } xf_choice_t;
/* Why a job stopped before copying anything. */
typedef enum { XE_NONE = 0, XE_NOSPACE, XE_INTO_SELF, XE_START, XE_NET } xf_fatal_t;

typedef struct {
    xf_op_t    op;
    xf_state_t state;
    long long  bytes_done, bytes_total;   /* bytes_total 0: progress by files */
    int        files_done, files_total, items;
    char       cur[XF_NAME];              /* file being copied / deleted */
    double     bps;                       /* smoothed bytes per second, 0 = unknown */
    int        eta_s;                     /* -1 = unknown */
    char       ask_name[XF_NAME];         /* XS_ASK: the name already in the folder */
    int        ask_dir;                   /* ... it is a folder */
    int        nerr, cancelled, dry, ok;  /* ok: items that finished */
    xf_fatal_t fatal;
    long long  need, avail;               /* XE_NOSPACE */
    char       why[96];                   /* XE_NET: what the server said, in words */
} xf_status_t;

/* Starts a job over names[0..n) inside src_dir (dst_dir unused for delete).
 * 0 = started, -1 = a job is still running, -2 = out of memory / thread. */
int  xf_start(xf_op_t op, const char *src_dir, const char (*names)[XF_NAME], int n, const char *dst_dir);
/* XF_GET (src_dir on the server, dst_dir on the card) / XF_PUT (the other way)
 * for the saved server `srv`. policy >= 0 answers every name clash with that
 * xf_choice_t (no dialog). */
int  xf_start_net(xf_op_t op, const char *srv, const char *src_dir, const char (*names)[XF_NAME], int n,
                  const char *dst_dir, int policy);
void xf_get(xf_status_t *out);
int  xf_active(void);                     /* planning, running or asking */
void xf_cancel(void);                     /* finished files are kept */
void xf_answer(xf_choice_t c, int apply_all);
/* Error i of the finished job: name (relative to the source folder) + reason. */
int  xf_error(int i, char *name, size_t cap, const char **why);
void xf_finish(void);                     /* XS_DONE -> XS_IDLE, joins the worker */

/* Folder size: 0 idle, 1 calculating, 2 done. */
int  xf_size_start(const char *path);
int  xf_size_get(long long *bytes, int *files, int *dirs);
void xf_size_stop(void);
