/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Settings -> system -> updates internals (docs/system-maintenance.md §updates).
 *
 *   settings_update.c       states, keys, jobs (check / download / install)
 *   settings_update_draw.c  the panel, hints, the row value
 *   settings_update_auto.c  cached result, automatic check + download policy,
 *                           the "update waiting" mark, the after-restart result
 *   settings_update_fake.c  POCKET_UPDATE_FAKE=<state> for snapshots
 *
 * Files under <card>/updates/ (all optional):
 *   .check    pocket-update's last good answer (state, latest, size, checked, notes)
 *   .seen     ours: notified / skipped / held / snoozed version (no repeated toast, "skip", "pause", "later")
 *   .last     ours: how the last install ended (result, version, from, when)
 *   .partial  a paused download, .partial.ver its version
 *   *.update.tar  a finished download, or a package copied to the card */

#include <time.h>
#include "domains/settings/settings_sys.h"

enum { U_IDLE = 0, U_CHECKING, U_UPTODATE, U_AVAILABLE, U_DOWNLOADING, U_PAUSED, U_READY, U_LOCAL,
       U_INSTALLING, U_INSTALLED, U_ERROR, U_NOWIFI,
       U_FLASH };   /* newer, but it needs the full image (kernel / initramfs too old) */
enum { UA_NONE = 0, UA_CHECK, UA_DOWNLOAD, UA_PAUSE, UA_RESUME, UA_DISCARD, UA_INSTALL, UA_LATER, UA_SKIP,
       UA_RETRY, UA_CLOSE, UA_WIFI, UA_RESTART, UA_DAY, UA_WEEK };
#define UPD_NOTES 24
#define UPD_KEYS 3

typedef struct {
    int  open, state, sel;
    int  later;                 /* "later" was pressed: the keys offer when to be reminded */
    char latest[32];            /* version on offer (feed), or of the package on the card (U_LOCAL) */
    char pkg[512];              /* package to install (U_READY / U_LOCAL) */
    char msg[160];              /* one line above the keys: why A did nothing */
    char err[160];
    int  err_retry;             /* JOB_* to retry from the error page */
    char notes[UPD_NOTES][204];
    int  nnotes, scroll, scroll_max;
    long long size, partial;    /* package bytes, bytes already downloaded */
    time_t checked;             /* last good check (epoch), 0 = never */
    int  auto_job;              /* the running check / download was started by the policy, not the user */
    char notified[32], skipped[32], held[32], snoozed[32];   /* .seen */
    time_t snooze_until;        /* 1 = until the next start (no clock) */
    char last_result[12], last_ver[32], last_from[32];   /* .last: "ok" / "failed" */
    time_t last_when;
} upd_t;
extern upd_t g_upd;

/* settings_update.c */
int  upd_keys(const char **lbl, int *style, int *action);   /* keys of the current state; returns how many */
void upd_start_check(int by_policy);
int  upd_start_download(int by_policy);   /* 0 = started */
void upd_job(job_state_t *out);           /* job_get(), or the fake job in snapshots */

/* settings_update_auto.c */
void upd_cache_load(void);       /* .check + .seen + .last + the card -> g_upd; sets the idle state when no job runs */
void upd_seen_save(void);
void upd_snooze(int days);       /* quiet about this version for that long; a newer one ends it */
int  upd_snoozing(void);
int  upd_ver_newer(const char *a, const char *b);   /* a > b, dotted numeric */
const char *upd_guard(int download);   /* NULL = fine, else why not (battery, space, wi-fi) */
int  upd_wifi_up(void);
void upd_checked_text(char *out, size_t cap);   /* "checked today at 14:05", "" when never */
void upd_policy_dl_failed(void);   /* an automatic download failed (e.g. checksum): wait RETRY_MS before the next */
int  upd_visible(void);   /* the panel is open AND on screen (drawn in the last 2.5 s): leaving with Home never clears open */
void upd_announce(app_ctx_t *ctx);   /* after a check: one toast per version */

/* settings_update_fake.c */
int  upd_fake_active(void);
void upd_fake_apply(void);
int  upd_fake_job(job_state_t *out);   /* 1 = filled */
