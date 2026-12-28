/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Settings -> system panels (docs/system-maintenance.md): updates, storage,
 * backup & restore, reset / previous system, and the first-boot setup wizard.
 * Each is a modal panel over the settings pane, like the controls panels.
 *
 *   settings_sys.c       routing, row summaries, shared drawing, guard rails
 *   settings_job.c       one helper process at a time (pocket-update,
 *                        pocket-backup) on a worker thread, read line by line
 *   settings_update.c    check -> notes -> download -> install and restart
 *   settings_storage.c   card usage, per-category walk on a worker thread
 *   settings_backup.c    back up / restore list
 *   settings_reset.c     reset settings (hold A 2 s), switch to previous system
 *   settings_setup*.c    first-boot wizard (REQ §28.1)
 *
 * Nothing here polls: the job thread wakes the main loop on each output line
 * (about once a second while a download or backup runs), and the storage walk
 * once when it finishes. */

#include <SDL.h>
#include <stddef.h>
#include "core/screen.h"
#include "domains/settings/settings_ui.h"

enum { SYS_NONE = 0, SYS_UPDATES, SYS_STORAGE, SYS_BACKUP, SYS_RESET, SYS_PREVIOUS, SYS_SETUP, SYS_HISTORY, SYS_ABOUT, SYS_ACHV };

void        settings_sys_open(app_ctx_t *ctx, int which);
int         settings_sys_is_open(void);
int         settings_sys_which(void);
void        settings_sys_on_action(app_ctx_t *ctx, input_action_t act);
void        settings_sys_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *settings_sys_hint(void);
const char *settings_sys_summary(int which);   /* value on the settings row */
void        settings_sys_sync(void);           /* settings screen entry: refresh row summaries */
void        settings_sys_tick(app_ctx_t *ctx); /* each settings frame: finished jobs, hold timers */
int         settings_sys_animating(void);      /* a hold-to-confirm fill runs: keep frames coming */

/* ---- settings_job.c: one helper at a time ---- */
enum { JOB_NONE = 0, JOB_CHECK, JOB_DOWNLOAD, JOB_APPLY, JOB_SWITCH, JOB_BACKUP, JOB_RESTORE, JOB_RESET };
typedef struct {
    int       kind;         /* JOB_* of the last started job */
    int       running;
    int       finished;     /* exited (stays set until job_clear) */
    int       exit_code;    /* 0 = ok; valid once finished */
    int       cancelled;
    long long done, total;  /* last "progress <done> <total>" */
    char      stage[32];    /* last "stage <name>" */
    char      result[256];  /* text after ok / ready / done */
    char      error[160];   /* last "pocket-*: <reason>" */
    char      out[2048];    /* every other line, '\n'-separated (check output) */
} job_state_t;

int         job_start(int kind, const char *const argv[]);   /* 0 = started */
void        job_cancel(void);                                /* SIGTERM to the helper's process group */
void        job_get(job_state_t *out);
int         job_busy(void);                                  /* a helper is running */
void        job_clear(void);                                 /* forget a finished job */
void        sys_wake(void);                                  /* wake the main loop (any thread) */
int         sys_thread(void *(*fn)(void *), void *arg);      /* detached pthread; 0 = started */
/* /usr/libexec/pocketos/<name>, $POCKET_LIBEXEC/<name>, or the repo copy (desktop). */
const char *sys_helper(const char *name);
const char *sys_data_root(void);   /* $POCKET_FILES_ROOT or /mnt/SD1 */
const char *sys_version(void);     /* $POCKET_VERSION, /etc/pocketos/version, else 0.1.0 (as pocket-update) */
/* Helpers that write may run: always on the handheld and the desktop preview;
 * in snapshot mode only with POCKETOS_SYS_LIVE=1 (a throwaway POCKET_FILES_ROOT). */
int         sys_live(void);
/* Value of key=... in a '\n'-separated block, "" if absent. */
const char *sys_kv(const char *text, const char *key, char *out, size_t cap);

/* ---- settings_sys.c: shared ---- */
void        sys_fmt_bytes(long long b, char *out, size_t cap);   /* "812 KB", "12.4 MB", "36.6 GB" */
int         sys_free_bytes(const char *path, long long *free_b, long long *total_b);  /* 0 = ok */
/* Guard rails for long writes: NULL when fine, else a lowercase reason.
 * need_free: bytes that must be free on the card (0 = skip); wifi: require a link. */
const char *sys_guard(long long need_free, int wifi);
void        sys_low_space_check(app_ctx_t *ctx);   /* toast once per boot below 500 MB free */
/* Keys at the bottom of a panel: labels[i] with styles[i], focus on sel. */
void        sys_keys(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, const char *const *labels,
                     const int *styles, int n, int sel);
/* Progress block: bar + "<done> of <total> · n %" (bytes) or "n of m files". */
void        sys_progress(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w,
                         long long done, long long total, int bytes);

/* ---- per-panel entry points (each returns 0 when it closed) ---- */
void        upd_open(void);
int         upd_on_action(app_ctx_t *ctx, input_action_t act);
void        upd_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *upd_hint(void);
void        upd_tick(app_ctx_t *ctx);
const char *upd_summary(void);

void        stor_open(void);
int         stor_on_action(app_ctx_t *ctx, input_action_t act);
void        stor_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *stor_hint(void);
const char *stor_summary(void);

void        bak_open(void);
int         bak_on_action(app_ctx_t *ctx, input_action_t act);
void        bak_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *bak_hint(void);
void        bak_tick(app_ctx_t *ctx);
const char *bak_summary(void);

void        rst_open(int page);   /* 0 = reset menu, 1 = previous system */
int         rst_on_action(app_ctx_t *ctx, input_action_t act);
void        rst_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *rst_hint(void);
void        rst_tick(app_ctx_t *ctx);
int         rst_animating(void);
const char *rst_slot_summary(void);
const char *rst_prev_summary(void);   /* "previous system" row: its version, "none yet", "x next start" */

/* settings_history.c: privacy & history > clear history (confirmation, cancel first). */
void        hist_open(void);
int         hist_on_action(app_ctx_t *ctx, input_action_t act);
void        hist_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *hist_hint(void);
const char *hist_summary(void);

/* settings_about.c: system > about (version, device, build, slot, card, licences). */
void        about_open(void);
int         about_on_action(app_ctx_t *ctx, input_action_t act);
void        about_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *about_hint(void);

/* settings_achv.c: games & apps > RetroAchievements (sign in, points, message while playing). */
void        acc_open(void);
int         acc_on_action(app_ctx_t *ctx, input_action_t act);
void        acc_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *acc_hint(void);
void        acc_tick(app_ctx_t *ctx, int shown);
const char *acc_summary(void);

/* settings_kofi.c: where to support PocketOS, and its QR code */
#define KOFI_URL  "https://ko-fi.com/tonysong"
#define KOFI_TEXT "ko-fi.com/tonysong"
int         kofi_qr_size(int px);   /* whole width with its light edge, for squares of px */
void        kofi_qr(SDL_Renderer *r, int x, int y, int px);

void        setup_open(void);
int         setup_on_action(app_ctx_t *ctx, input_action_t act);
void        setup_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *setup_hint(void);
