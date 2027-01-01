/* SPDX-License-Identifier: AGPL-3.0-only */
/* Wall clock + pocket-time helper jobs (core/clock.h, docs/date-time.md). */
#define _POSIX_C_SOURCE 200809L
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "core/motion.h"
#include "core/prefs.h"
#include "core/sys_hw.h"

#include <SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define HELPER "/usr/libexec/pocketos/pocket-time"
#define SRC_FILE "/run/pocketos/clock-source"

static int    g_sim;        /* 1 = simulated clock (desktop / snapshot) */
static time_t g_sim_off;    /* simulated - real seconds */
static time_t g_fake;       /* POCKETOS_FAKE_CLOCK */

/* Real clock changes only on the handheld, outside snapshot mode. */
static int real_clock(void) { return sys_hw_is_handheld() && !dev_snapshot_active(); }

void clock_init(void) {
    g_sim = !real_clock();
    const char *fake = getenv("POCKETOS_FAKE_CLOCK");
    if (g_sim && fake && fake[0]) g_sim_off = (g_fake = (time_t)strtoll(fake, NULL, 10)) - time(NULL);
    clock_apply_tz(prefs_get()->time_zone, 0);
}

time_t clock_now(void) {
    if (g_sim && g_fake && motion_step() > 0) return g_fake + (time_t)(motion_now() / 1000);   /* scripts/test-motion.sh: in step with the moves */
    return time(NULL) + (g_sim ? g_sim_off : 0);
}
int    clock_valid(void) { return clock_now() >= CLOCK_VALID_EPOCH; }

void clock_local(struct tm *out) {
    time_t t = clock_now();
    if (!localtime_r(&t, out)) memset(out, 0, sizeof(*out));
}

void clock_hm(char *out, size_t cap, int h24) {
    if (!clock_valid()) { snprintf(out, cap, "--:--"); return; }
    struct tm tm;
    clock_local(&tm);
    if (h24) snprintf(out, cap, "%02d:%02d", tm.tm_hour, tm.tm_min);
    else snprintf(out, cap, "%d:%02d %s", (tm.tm_hour + 11) % 12 + 1, tm.tm_min, tm.tm_hour < 12 ? "am" : "pm");
}

void clock_apply_tz(int idx, int persist) {
    const char *tz = clock_tz_posix(idx);
    setenv("TZ", tz, 1);
    tzset();
    if (!persist || dev_snapshot_active()) return;
    char dir[512], path[544];
    prefs_dir(dir, sizeof(dir));
    if (!dir[0]) return;
    snprintf(path, sizeof(path), "%s/TZ", dir);
    FILE *fp = fopen(path, "w");
    if (!fp) return;
    fprintf(fp, "%s\n", tz);
    fclose(fp);
}

static Uint32 g_src_at;   /* 0 = re-read the source file */

int clock_source(void) {
    static int cached = CLOCK_SRC_NONE;
    Uint32 now = SDL_GetTicks();
    if (g_src_at && now - g_src_at < 2000) return cached;
    g_src_at = now ? now : 1;
    char w[16] = "";
    FILE *fp = real_clock() ? fopen(SRC_FILE, "r") : NULL;
    if (fp) { if (!fgets(w, sizeof(w), fp)) w[0] = '\0'; fclose(fp); }
    w[strcspn(w, "\r\n")] = '\0';
    cached = !strcmp(w, "ntp") ? CLOCK_SRC_NTP : !strcmp(w, "manual") ? CLOCK_SRC_MANUAL
           : !strcmp(w, "rtc") ? CLOCK_SRC_RTC : !strcmp(w, "saved") ? CLOCK_SRC_SAVED : CLOCK_SRC_NONE;
    if (g_sim && g_sim_off != 0 && clock_valid()) cached = CLOCK_SRC_MANUAL;   /* desktop: set by hand */
    return cached;
}

/* ---- helper jobs ---- */

static volatile int g_job = CLOCK_JOB_IDLE;
static int g_kind;
static char g_cmd[160];

static int job_thread(void *arg) {
    (void)arg;
    char *const argv[] = {"sh", "-c", g_cmd, NULL};
    pid_t pid;
    int rc = -1;   /* not system(): "timeout" could not end ntpd then (core/fsx.h), and the job never did without internet */
    if (fsx_spawn(&pid, "/bin/sh", NULL, argv) == 0)
        while (waitpid(pid, &rc, 0) < 0) if (errno != EINTR) { rc = -1; break; }
    g_job = (rc == 0) ? CLOCK_JOB_OK : CLOCK_JOB_FAILED;
    return 0;
}

static int job_start(int kind, const char *args) {
    if (g_job == CLOCK_JOB_RUNNING) return -1;
    if (access(HELPER, X_OK) != 0) return -1;
    snprintf(g_cmd, sizeof(g_cmd), HELPER " %s >/dev/null 2>&1", args);
    g_kind = kind;
    g_job = CLOCK_JOB_RUNNING;
    SDL_Thread *t = SDL_CreateThread(job_thread, "pocket-time", NULL);
    if (!t) { g_job = CLOCK_JOB_IDLE; return -1; }
    SDL_DetachThread(t);
    return 0;
}

int clock_set(time_t t) {
    if (g_sim) {
        g_sim_off = t - time(NULL);
        g_kind = CLOCK_KIND_SET;
        g_job = CLOCK_JOB_OK;
        return 0;
    }
    char args[32];
    snprintf(args, sizeof(args), "set @%lld", (long long)t);
    return job_start(CLOCK_KIND_SET, args);
}

int clock_sync_start(void) { return g_sim ? -1 : job_start(CLOCK_KIND_SYNC, "sync"); }
int clock_job_busy(void) { return g_job == CLOCK_JOB_RUNNING; }

int clock_job_take(int *kind) {
    int j = g_job;
    if (j != CLOCK_JOB_OK && j != CLOCK_JOB_FAILED) return CLOCK_JOB_IDLE;
    g_job = CLOCK_JOB_IDLE;
    g_src_at = 0;
    if (kind) *kind = g_kind;
    return j;
}
