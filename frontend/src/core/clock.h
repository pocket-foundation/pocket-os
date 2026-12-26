/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Wall clock, time zone and the pocket-time helper (docs/date-time.md).
 *
 * The Brick Pro RTC is not battery-backed: after a cold boot the clock reads
 * 1970 until S08pocket-clock restores a saved time, NTP syncs, or the user sets
 * it. Anything that shows a date or time asks clock_valid() first.
 *
 * Time zones are POSIX TZ strings from a curated table (the image ships no
 * tzdata): the index lives in settings.conf (time_zone), the UI process exports
 * TZ (inherited by RetroArch / ports) and writes the string to
 * <prefs dir>/TZ for login shells and scripts.
 *
 * Desktop / snapshot: never touches the host clock. POCKETOS_FAKE_CLOCK=<epoch>
 * starts a simulated clock (0 = unset, shows the first-boot prompt); setting the
 * time only moves that simulation. */

#include <stddef.h>
#include <time.h>

#define CLOCK_VALID_EPOCH 1735689600L   /* 2025-01-01 00:00 UTC: earlier = "not set" */
#define CLOCK_TZ_COUNT 33                /* entries in core/clock_tz.c (append only) */

void   clock_init(void);           /* after prefs load: TZ from prefs, desktop fake clock */
time_t clock_now(void);
int    clock_valid(void);
void   clock_local(struct tm *out);   /* local broken-down clock_now() */
/* "14:05" / "2:05 pm"; "--:--" while the clock is not set. */
void   clock_hm(char *out, size_t cap, int h24);

/* Time zone table (core/clock_tz.c). Index is what settings.conf stores. */
const char *clock_tz_name(int idx);    /* "jakarta (wib)" */
const char *clock_tz_offset(int idx);  /* "utc+7" (standard time) */
const char *clock_tz_posix(int idx);   /* "WIB-7" */
/* setenv TZ + tzset; persist = also write <prefs dir>/TZ (skipped in snapshot mode). */
void        clock_apply_tz(int idx, int persist);

/* Clock source from /run/pocketos/clock-source (cached ~2 s). */
enum { CLOCK_SRC_NONE = 0, CLOCK_SRC_RTC, CLOCK_SRC_SAVED, CLOCK_SRC_NTP, CLOCK_SRC_MANUAL };
int    clock_source(void);

/* Background pocket-time jobs (never block the UI). */
enum { CLOCK_JOB_IDLE = 0, CLOCK_JOB_RUNNING, CLOCK_JOB_OK, CLOCK_JOB_FAILED, CLOCK_JOB_UNAVAILABLE };
enum { CLOCK_KIND_SET = 0, CLOCK_KIND_SYNC };
/* Sets the system clock + RTC to t (desktop: the simulation). 0 = started. */
int    clock_set(time_t t);
/* One-shot NTP sync. 0 = started, -1 = no helper (desktop) or a job runs. */
int    clock_sync_start(void);
int    clock_job_busy(void);
/* Finished job, reported once: returns CLOCK_JOB_OK/FAILED and its kind, else IDLE. */
int    clock_job_take(int *kind);
