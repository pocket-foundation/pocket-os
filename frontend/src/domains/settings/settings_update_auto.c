/* SPDX-License-Identifier: AGPL-3.0-only */
/* Automatic updates (settings > system > look for updates; docs/system-maintenance.md
 * §automatic updates) and what the updater remembers between restarts.
 *
 * Policy, evaluated from the frame hook at most once a minute and only while
 * frames are drawn anyway (no timer, no thread, nothing while a game runs):
 *   off            never
 *   check only     one `pocket-update check` a day, and only if wi-fi is ALREADY
 *                  connected (the radio is never turned on, nothing scans), the
 *                  screen is on or the charger is in, and the battery is >= 20 %
 *                  or charging. A failed check waits 6 h. Result: one toast per
 *                  version and a mark on settings / the updates row.
 *   check + download   the same, and the package downloads while the charger is
 *                  in (paused when it comes out or a game starts; resumes later).
 * Installing is never automatic. Not due = one integer compare per frame. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_upd_priv.h"
#include "domains/settings/settings_screen.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/sys_hw.h"
#include "core/sys_notice.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define EVAL_MS   60000u
#define RETRY_MS  (6u * 3600u * 1000u)
#define DAY_S     86400

static Uint32 g_next_eval, g_fail_until, g_dl_retry;

void upd_policy_dl_failed(void) { g_dl_retry = SDL_GetTicks() + RETRY_MS; }
static int    g_started, g_game, g_boot_checked;

static void upd_path(char *out, size_t cap, const char *leaf) {
    snprintf(out, cap, "%.600s/updates/%s", sys_data_root(), leaf);
}

static void slurp(const char *leaf, char *out, size_t cap) {
    char p[700];
    upd_path(p, sizeof(p), leaf);
    out[0] = '\0';
    FILE *fp = fopen(p, "r");
    if (!fp) return;
    size_t n = fread(out, 1, cap - 1, fp);
    out[n] = '\0';
    fclose(fp);
}

int upd_ver_newer(const char *a, const char *b) {
    while (*a || *b) {
        long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
        if (x != y) return x > y;
        while (*a && (*a < '0' || *a > '9')) ++a;
        while (*b && (*b < '0' || *b > '9')) ++b;
    }
    return 0;
}

/* Newest *.update.tar or *.update.tar.xz in <card>/updates/ ("pocketos-<board>-<version>.update.tar"). */
static int local_package(char *path, size_t cap, char *ver, size_t vcap, long long *size) {
    char dir[700], best[256] = "";
    upd_path(dir, sizeof(dir), "");
    DIR *d = opendir(dir);
    ver[0] = '\0';
    if (!d) return 0;
    for (struct dirent *e; (e = readdir(d)) != NULL; ) {
        size_t n = strlen(e->d_name);
        if (n >= sizeof(best)) continue;
        if (n > 3 && strcmp(e->d_name + n - 3, ".xz") == 0) n -= 3;
        if (e->d_name[0] == '.' || n < 12 || strncmp(e->d_name + n - 11, ".update.tar", 11) != 0) continue;
        char v[32] = "";
        const char *dash = e->d_name + n - 11;
        while (dash > e->d_name && dash[-1] != '-') --dash;
        snprintf(v, sizeof(v), "%.*s", (int)(e->d_name + n - 11 - dash), dash);
        if (!best[0] || upd_ver_newer(v, ver)) { snprintf(best, sizeof(best), "%s", e->d_name); snprintf(ver, vcap, "%s", v); }
    }
    closedir(d);
    if (!best[0]) return 0;
    snprintf(path, cap, "%.250s%.255s", dir, best);
    struct stat sb;
    *size = stat(path, &sb) == 0 ? (long long)sb.st_size : 0;
    return 1;
}

int upd_snoozing(void) {
    const upd_t *u = &g_upd;
    if (!u->snoozed[0] || strcmp(u->snoozed, u->latest) != 0) return 0;
    if (u->snooze_until <= 1 || !clock_valid()) return 1;   /* no clock: quiet until the next start */
    time_t now = clock_now();
    return now < u->snooze_until && u->snooze_until - now <= 8 * DAY_S;   /* further away: the clock was wrong */
}

void upd_snooze(int days) {
    upd_t *u = &g_upd;
    snprintf(u->snoozed, sizeof(u->snoozed), "%s", u->latest);
    u->snooze_until = clock_valid() ? clock_now() + (time_t)days * DAY_S : 1;
    u->notified[0] = '\0';   /* say it once more when the time is up */
    upd_seen_save();
}

static int waiting(void) {
    const upd_t *u = &g_upd;
    if (u->state == U_LOCAL) return upd_ver_newer(u->latest, sys_version());
    if (upd_snoozing()) return 0;
    if (u->state == U_READY) return strcmp(u->skipped, u->latest) != 0;
    return (u->state == U_AVAILABLE || u->state == U_PAUSED) && strcmp(u->skipped, u->latest) != 0;
}
int settings_update_waiting(void) { return sys_notice(SYS_NOTICE_UPDATE); }

void upd_cache_load(void) {
    upd_t *u = &g_upd;
    char t[8192], st[24], num[32], pv[32], lpath[512], lver[32];
    long long lsize = 0;
    if (upd_fake_active()) { upd_fake_apply(); return; }
    if (u->state == U_INSTALLED) return;   /* only a restart is left to do */
    slurp(".check", t, sizeof(t));
    sys_kv(t, "state", st, sizeof(st));
    sys_kv(t, "latest", u->latest, sizeof(u->latest));
    u->size = atoll(sys_kv(t, "size", num, sizeof(num)));
    int flash = !strcmp(sys_kv(t, "blocked", pv, sizeof(pv)), "flash");
    u->checked = (time_t)atoll(sys_kv(t, "checked", num, sizeof(num)));
    u->nnotes = 0;
    for (const char *l = t; l && *l && u->nnotes < UPD_NOTES; ) {
        const char *nl = strchr(l, '\n');
        int len = nl ? (int)(nl - l) : (int)strlen(l);
        if (len > 5 && !strncmp(l, "note=", 5)) snprintf(u->notes[u->nnotes++], sizeof(u->notes[0]), "%.*s", len - 5, l + 5);
        l = nl ? nl + 1 : NULL;
    }
    slurp(".seen", t, sizeof(t));
    sys_kv(t, "notified", u->notified, sizeof(u->notified));
    sys_kv(t, "skipped", u->skipped, sizeof(u->skipped));
    sys_kv(t, "held", u->held, sizeof(u->held));
    sys_kv(t, "snoozed", u->snoozed, sizeof(u->snoozed));
    u->snooze_until = (time_t)atoll(sys_kv(t, "snooze_until", num, sizeof(num)));
    slurp(".last", t, sizeof(t));
    sys_kv(t, "result", u->last_result, sizeof(u->last_result));
    sys_kv(t, "version", u->last_ver, sizeof(u->last_ver));
    sys_kv(t, "from", u->last_from, sizeof(u->last_from));
    u->last_when = (time_t)atoll(sys_kv(t, "when", num, sizeof(num)));
    if (job_busy()) {   /* a job owns the state until upd_tick() sees it end */
        job_state_t j;
        job_get(&j);
        if (j.kind == JOB_CHECK || j.kind == JOB_DOWNLOAD || j.kind == JOB_APPLY) return;
    }
    int avail = !strcmp(st, "available") && upd_ver_newer(u->latest, sys_version());
    int local = local_package(lpath, sizeof(lpath), lver, sizeof(lver), &lsize);
    u->pkg[0] = '\0';
    u->partial = 0;
    if (avail && local && !strcmp(lver, u->latest)) {
        u->state = U_READY;
        snprintf(u->pkg, sizeof(u->pkg), "%s", lpath);
    } else if (local && (!avail || upd_ver_newer(lver, u->latest))) {   /* copied to the card by hand or by the companion */
        u->state = U_LOCAL;
        snprintf(u->pkg, sizeof(u->pkg), "%s", lpath);
        snprintf(u->latest, sizeof(u->latest), "%s", lver);
        u->size = lsize;
        u->nnotes = 0;
    } else if (avail && flash) {
        u->state = U_FLASH;
    } else if (avail) {
        char p[700];
        struct stat sb;
        slurp(".partial.ver", pv, sizeof(pv));
        pv[strcspn(pv, "\r\n")] = '\0';
        upd_path(p, sizeof(p), ".partial");
        if (!strcmp(pv, u->latest) && stat(p, &sb) == 0) u->partial = (long long)sb.st_size;
        u->state = u->partial > 0 ? U_PAUSED : U_AVAILABLE;
    } else {
        u->state = u->checked ? U_UPTODATE : U_IDLE;
    }
    sys_notice_set(SYS_NOTICE_UPDATE, waiting());
}

void upd_seen_save(void) {
    char p[700];
    sys_notice_set(SYS_NOTICE_UPDATE, waiting());
    if (!sys_live()) return;
    upd_path(p, sizeof(p), ".seen");
    FILE *fp = fopen(p, "w");
    if (!fp) return;
    fprintf(fp, "notified=%s\nskipped=%s\nheld=%s\nsnoozed=%s\nsnooze_until=%lld\n", g_upd.notified, g_upd.skipped, g_upd.held,
            g_upd.snoozed, (long long)g_upd.snooze_until);
    fclose(fp);
}

void upd_announce(app_ctx_t *ctx) {
    upd_t *u = &g_upd;
    int flash = u->state == U_FLASH && !upd_snoozing() && strcmp(u->skipped, u->latest) != 0;
    if ((!waiting() && !flash) || u->state == U_LOCAL || !strcmp(u->notified, u->latest)) return;
    if (!upd_visible()) {
        char m[96];
        snprintf(m, sizeof(m), "PocketOS %.20s is available \xC2\xB7 settings \xE2\x80\xBA system", u->latest);
        shell_toast(ctx, m, 0);
    }
    snprintf(u->notified, sizeof(u->notified), "%s", u->latest);
    upd_seen_save();
}

int upd_wifi_up(void) {
    if (sys_hw_is_handheld()) return sys_hw_wifi_state() == 1;
    const char *fake = getenv("POCKET_NET_FAKE");   /* desktop / snapshot */
    return !fake || !fake[0] || !strcmp(fake, "connected");
}

const char *upd_guard(int download) {
    const char *f = getenv("POCKET_UPDATE_FAKE");
    if (f && dev_snapshot_active() && strstr(f, "nospace")) return "Not enough space: needs 664 MB free, 212 MB left";
    if (download) return sys_guard(g_upd.size * 2 + 64LL * 1024 * 1024, 1);
    return sys_guard(g_upd.size + 32LL * 1024 * 1024, 0);
}

void upd_checked_text(char *out, size_t cap) {
    time_t was = g_upd.checked, now = clock_now();
    out[0] = '\0';
    if (!was) return;
    if (!clock_valid() || was > now) { snprintf(out, cap, "Checked earlier"); return; }
    struct tm a, b;
    localtime_r(&was, &a);
    localtime_r(&now, &b);
    long days = (long)((now - was) / DAY_S);
    if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday) {
        char hm[16];
        strftime(hm, sizeof(hm), prefs_get()->time_24h ? "%H:%M" : "%I:%M %p", &a);
        for (char *c = hm; *c; ++c) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
        snprintf(out, cap, "Checked today at %s", hm[0] == '0' && !prefs_get()->time_24h ? hm + 1 : hm);
    } else if (days <= 1) snprintf(out, cap, "Checked yesterday");
    else if (days < 60) snprintf(out, cap, "Checked %ld days ago", days);
    else snprintf(out, cap, "Checked a long time ago");
}

/* Auto checks never leave a developer's desk for the real feed: off the
 * handheld they need an explicit POCKET_UPDATE_FEED (a local fake). */
static int policy_allowed(void) {
    if (dev_snapshot_active()) return 0;
    const char *feed = getenv("POCKET_UPDATE_FEED");
    return sys_hw_is_handheld() || (feed && feed[0]);
}

static int check_due(void) {
    if (!clock_valid()) return !g_boot_checked;   /* no clock: once per boot */
    time_t now = clock_now();
    return !g_upd.checked || g_upd.checked > now || now - g_upd.checked >= DAY_S;
}

/* A download the policy started (not the user): the screen may go dark, and it
 * stops when its conditions end. settings_sys_busy() leaves it out. */
int settings_update_background(void) {
    job_state_t j;
    if (!g_upd.auto_job || !job_busy()) return 0;
    job_get(&j);
    return j.kind == JOB_DOWNLOAD;
}

void settings_update_auto(app_ctx_t *ctx, int screen_off, int game) {
    upd_t *u = &g_upd;
    if (!g_started) {   /* first frame: what the last check found, for the mark on home and settings */
        g_started = 1;
        upd_cache_load();
        if (u->snoozed[0] && u->snooze_until <= 1) { u->snoozed[0] = '\0'; upd_seen_save(); }
        g_next_eval = SDL_GetTicks() + 20000u;
    }
    if (game != g_game) {
        g_game = game;
        if (game && settings_update_background()) job_cancel();   /* resumes on the charger after the game */
    }
    if (game) return;
    Uint32 now = SDL_GetTicks();
    if ((Sint32)(now - g_next_eval) < 0) return;
    g_next_eval = now + EVAL_MS;
    if (!screen_off && u->snoozed[0] && !upd_snoozing() && !job_busy() && !upd_visible()) {   /* the reminder is due */
        u->snoozed[0] = '\0';
        upd_seen_save();
        upd_announce(ctx);
    }
    int mode = prefs_get()->auto_update, pct = -1, chg = sys_hw_charger_present();
    if (settings_update_background() && (!chg || mode != 2)) { job_cancel(); return; }
    if (!mode || !policy_allowed() || job_busy() || upd_visible()) return;
    sys_hw_get_battery(&pct, NULL);
    if ((screen_off && !chg) || (!chg && pct >= 0 && pct < 20)) return;
    if (!upd_wifi_up()) return;
    if (check_due()) {
        if (g_fail_until && (Sint32)(now - g_fail_until) < 0) return;   /* the last try failed: wait */
        g_boot_checked = 1;
        g_fail_until = now + RETRY_MS;   /* a good answer moves "checked" on, so this no longer matters */
        upd_start_check(1);
        return;
    }
    g_fail_until = 0;
    if (g_dl_retry && (Sint32)(now - g_dl_retry) < 0) return;
    int failed = !strcmp(u->last_result, "failed") && !strcmp(u->last_ver, u->latest);   /* never fetch again what did not boot */
    if (mode == 2 && chg && (u->state == U_AVAILABLE || u->state == U_PAUSED) && strcmp(u->skipped, u->latest) != 0 &&
        strcmp(u->held, u->latest) != 0 && !upd_snoozing() && !failed) {
        g_dl_retry = now + (upd_start_download(1) == 0 ? 10u * EVAL_MS : RETRY_MS);   /* a dropped link: again in 10 min */
    }
}

/* Once after boot (shell/first_boot.c): pocket-update apply left updates/.pending
 * with the versions and the boot id. A different boot id means the handheld has
 * restarted since: the running version tells whether the new slot came up. The
 * outcome goes to updates/.last so the updates panel can explain it later. */
int settings_sys_boot_result(app_ctx_t *ctx) {
    char p[700], text[512], id[64] = "", to[32], from[32], bid[64], msg[160];
    slurp(".pending", text, sizeof(text));
    if (!text[0]) return 0;
    const char *e = getenv("POCKETOS_BOOT_ID");
    FILE *fp;
    if (e && e[0]) snprintf(id, sizeof(id), "%s", e);
    else if ((fp = fopen("/proc/sys/kernel/random/boot_id", "r"))) {
        if (!fgets(id, sizeof(id), fp)) id[0] = '\0';
        id[strcspn(id, "\r\n")] = '\0';
        fclose(fp);
    }
    sys_kv(text, "boot_id", bid, sizeof(bid));
    if (!id[0] || !strcmp(id, bid)) return 0;   /* same boot: the restart is still to come */
    sys_kv(text, "to_version", to, sizeof(to));
    sys_kv(text, "from_version", from, sizeof(from));
    int ok = to[0] && !strcmp(to, sys_version());
    if (ok) snprintf(msg, sizeof(msg), "Updated to PocketOS %.30s", to);
    /* Calm and short: a toast holds one line (~60 characters in the modern UI); the
     * updates panel's note card says it in full ("the update to X didn't start, so
     * PocketOS went back to Y by itself. nothing was lost."). */
    else snprintf(msg, sizeof(msg), "%.20s didn't start: back on %.20s, nothing was lost", to[0] ? to : "the update",
                  sys_version());
    shell_toast(ctx, msg, !ok);
    if (sys_live()) {
        upd_path(p, sizeof(p), ".last");
        if ((fp = fopen(p, "w"))) {
            fprintf(fp, "result=%s\nversion=%s\nfrom=%s\nwhen=%lld\n", ok ? "ok" : "failed", to, from,
                    clock_valid() ? (long long)clock_now() : 0LL);
            fclose(fp);
        }
        upd_path(p, sizeof(p), ".pending");
        unlink(p);
    }
    upd_cache_load();
    return 1;
}
