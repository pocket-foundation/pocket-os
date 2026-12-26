/* SPDX-License-Identifier: AGPL-3.0-only */
/* Records each suspend in the UI log: time asleep, battery before and after, wake irq. */
#ifdef __linux__
#define _GNU_SOURCE   /* CLOCK_BOOTTIME */
#endif
#include "core/sleep_log.h"
#include "core/sys_hw_priv.h"
#include "platform/platform.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define BATT DEV_BATTERY "/capacity"

static double g_boot0, g_mono0;
static int g_pct0;

static double secs(clockid_t id) {
    struct timespec ts = {0};
    clock_gettime(id, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

#ifdef CLOCK_BOOTTIME
#define CLOCK_ALL CLOCK_BOOTTIME   /* goes on while suspended; CLOCK_MONOTONIC stands still */
#else
#define CLOCK_ALL CLOCK_MONOTONIC
#endif

void sleep_log_begin(void) {
    g_boot0 = secs(CLOCK_ALL);
    g_mono0 = secs(CLOCK_MONOTONIC);
    g_pct0 = sys_hw_read_int(BATT);
}

void sleep_log_end(int ok, int err) {
    double all = secs(CLOCK_ALL) - g_boot0, awake = secs(CLOCK_MONOTONIC) - g_mono0;
    fprintf(stderr, "[PocketOS] suspend %s: asleep %.0f s, suspend + resume %.1f s, battery %d%% -> %d%%, wake irq %d%s%s\n",
            ok ? "ok" : "FAILED", all - awake, awake, g_pct0, sys_hw_read_int(BATT),
            sys_hw_read_int("/sys/power/pm_wakeup_irq"), ok ? "" : ", ", ok ? "" : strerror(err));
}
