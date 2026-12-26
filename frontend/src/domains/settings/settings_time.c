/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> date & time rows (docs/date-time.md). The state lines are
 * deduced cheaply: clock year (core/clock.h), the boot/sync source file and the
 * wi-fi address. ntpd only runs on an explicit "sync now" (or "set by
 * itself" switched on while connected); the wi-fi hooks do the rest. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_priv.h"
#include "domains/settings/settings_screen.h"
#include "domains/settings/settings_net.h"
#include "core/clock.h"
#include "core/prefs.h"

#include <stdio.h>
#include <string.h>

static int wifi_up(void) { return settings_net_address()[0] != '\0'; }

int set_time_can_sync(void) { return wifi_up() || clock_job_busy(); }

const char *set_time_help(const setting_item_t *it) {
    if (it->id == SID_DATE_TIME && !clock_valid()) return "The clock is not set. First the date, then the time.";
    if (it->id == SID_TZ) {
        static char buf[96];
        snprintf(buf, sizeof(buf), "%s. The clock, recent activity and games all use it.", clock_tz_offset(prefs_get()->time_zone));
        return buf;
    }
    if (it->id != SID_TIME_AUTO) return NULL;
    int src = clock_source();
    if (!clock_valid()) return "The clock is not set. Connect to Wi-Fi, or set the date and time below.";
    if (!it->value) return src == CLOCK_SRC_MANUAL ? "You set the clock by hand." : NULL;
    if (clock_job_busy()) return "Asking for the time\xE2\x80\xA6";
    if (src == CLOCK_SRC_NTP) return "The clock was set over Wi-Fi. Off: you set it yourself.";
    return wifi_up() ? "Wi-Fi is on, but the clock was not set by it yet." : "Sets the clock when Wi-Fi connects.";
}

int set_time_format(const setting_item_t *it, char *out, size_t cap) {
    if (it->id == SID_TIME_SYNC) {
        snprintf(out, cap, "%s", clock_job_busy() ? "Asking\xE2\x80\xA6" : wifi_up() ? "" : "Connect to Wi-Fi first");
        return 1;
    }
    if (it->id == SID_TZ) { snprintf(out, cap, "%s", clock_tz_name(prefs_get()->time_zone)); return 1; }
    if (it->id != SID_DATE_TIME) return 0;
    if (!clock_valid()) { snprintf(out, cap, "Not set"); return 1; }
    static const char *const mon[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    struct tm tm;
    char hm[16];
    clock_local(&tm);
    clock_hm(hm, sizeof(hm), prefs_get()->time_24h);
    snprintf(out, cap, "%d %s %04d \xC2\xB7 %s", tm.tm_mday, mon[(tm.tm_mon % 12 + 12) % 12], tm.tm_year + 1900, hm);
    return 1;
}

int set_time_open(app_ctx_t *ctx, const setting_item_t *it) {
    if (it->id == SID_TIME_SYNC) {
        if (clock_job_busy()) return 1;   /* the row already says "asking" */
        if (!wifi_up()) shell_toast(ctx, "Connect to Wi-Fi first", 1);
        else if (clock_sync_start() != 0) shell_toast(ctx, "Works on the handheld only", 0);
        return 1;
    }
    if (it->id == SID_DATE_TIME) settings_time_open(TE_DATE);
    else if (it->id == SID_TZ) settings_time_open(TE_TZ);
    else return 0;
    return 1;
}

void set_time_auto_apply(int on) {
    if (on && wifi_up() && !clock_job_busy()) clock_sync_start();
}

void set_time_auto_off(void) {
    if (prefs_get()->time_auto) set_pref_store(SID_TIME_AUTO, 0);
    set_row(SID_TIME_AUTO)->value = 0;
}

/* Shell, once per frame: report a finished pocket-time job. */
void settings_time_tick(app_ctx_t *ctx) {
    int kind = 0, j = clock_job_take(&kind);
    if (j == CLOCK_JOB_OK) shell_toast(ctx, kind == CLOCK_KIND_SYNC ? "Clock synced" : "Clock set", 0);
    else if (j == CLOCK_JOB_FAILED)
        shell_toast(ctx, kind == CLOCK_KIND_SYNC ? "Couldn't reach a time server" : "Couldn't set the clock", 1);
}
