/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Pictures of a folder on a network place, shown by the Photos viewer.
 * Domains cannot include each other, so Files fills this seam (the folder's
 * pictures in the order Files listed them, plus the fetch operations) and
 * Photos consumes it: it steps through the list and asks for the picture on
 * screen and its two neighbours. Nothing here touches the network or the card:
 * the ops do (Files runs `pocket-netfs get` into a small cache folder, one file
 * at a time, and wakes the main loop with an SDL event when a fetch ends).
 *
 * Flow: rp_begin() + rp_add() ... + rp_commit(start), then
 * open_request_set(DOMAIN_PHOTOS, NULL, NULL) and shell_push(); Photos' on_enter
 * sees rp_take(). rp_pump() runs only while the viewer draws (after an input or
 * a wake event): nothing polls. rp_close() stops a fetch in flight (SIGTERM,
 * partial file removed) and deletes the cached copies. */
#include <stddef.h>

#define RP_MAX 512
#define RP_KEEP 2   /* cached copies kept within +-2 of the picture on screen: at most 5 files */

enum { RP_NONE = 0, RP_FETCH, RP_READY, RP_FAIL };

typedef struct {
    int  (*start)(const char *name);                     /* starts fetching one name; 0 = started */
    int  (*poll)(int *ok, char *why, size_t cap);        /* 1 = the started fetch ended (why: lowercase copy) */
    void (*cancel)(void);                                /* stops the running fetch, removes its partial file */
    void (*drop)(const char *name);                      /* deletes one cached copy */
    void (*end)(void);                                   /* session over: delete every cached copy */
    void (*path)(const char *name, char *out, size_t cap);   /* where a fetched name lives */
} rp_ops_t;

void rp_begin(const rp_ops_t *ops, const char *label);   /* ends an older session first */
int  rp_add(const char *name, long long size, long long mtime);   /* -1 when full */
void rp_commit(int start);                               /* hands the session to Photos */
int  rp_take(int *start);                                /* 1 once after rp_commit() */
int  rp_active(void);
void rp_close(void);

int         rp_count(void);
const char *rp_name(int i);
long long   rp_size(int i);
long long   rp_mtime(int i);
const char *rp_label(void);                              /* the remote folder's name */
int         rp_state(int i);                             /* RP_* */
const char *rp_why(int i);                               /* RP_FAIL reason */
int         rp_path(int i, char *out, size_t cap);       /* 0 when RP_READY */

/* Collects an ended fetch, trims the cache to cur +- RP_KEEP and starts the
 * next wanted fetch: cur, then (once cur is decided) cur + dir, cur - dir.
 * cur < 0: only collect. Returns 1 when a state changed. */
int  rp_pump(int cur, int dir);

/* Snapshot mode only (POCKETOS_SNAP_RPICS=<local folder>): a fake session over
 * local pictures, nothing copied or deleted; POCKETOS_SNAP_RPICS_MODE=loading
 * keeps every fetch running, =fail fails the second picture. 1 = started. */
int  rp_snapshot_begin(void);
