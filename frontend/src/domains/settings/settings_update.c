/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> system -> updates (docs/system-maintenance.md §updates):
 * check -> version + notes -> download (pause keeps the partial file, resume
 * goes on from it) -> SHA-256 verify (pocket-update) -> install and restart.
 * Every step is a pocket-update job (settings_job.c). Guard rails before a
 * download or an install: battery >= 30 % or the charger, free card space,
 * wi-fi for the download. A download the user started keeps the screen on
 * (main_idle.c); one the policy started does not (settings_update_auto.c).
 * A package copied to <card>/updates/ installs without wi-fi (U_LOCAL). */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_upd_priv.h"
#include "domains/settings/settings_net.h"
#include "core/kb.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

upd_t g_upd;

void upd_job(job_state_t *out) { if (!upd_fake_job(out)) job_get(out); }

static int run(int kind, const char *a1, const char *a2, int by_policy) {
    const char *b = sys_helper("pocket-update");
    const char *argv[] = {b, a1, a2, NULL};
    g_upd.msg[0] = '\0';
    if (!b) {
        if (by_policy) return -1;
        snprintf(g_upd.err, sizeof(g_upd.err), "The updater is not installed");
        g_upd.err_retry = 0;
        g_upd.state = U_ERROR;
        return -1;
    }
    if (job_start(kind, argv) != 0) {
        if (!by_policy) snprintf(g_upd.msg, sizeof(g_upd.msg), job_busy() ? "Another task is still running" : "Not available here");
        return -1;
    }
    g_upd.auto_job = by_policy;
    return 0;
}

void upd_start_check(int by_policy) {
    if (!by_policy && !upd_wifi_up()) { g_upd.state = U_NOWIFI; g_upd.sel = 0; return; }
    if (run(JOB_CHECK, "check", NULL, by_policy) == 0) g_upd.state = U_CHECKING;
}

int upd_start_download(int by_policy) {
    const char *why = upd_guard(1);
    if (why) { if (!by_policy) snprintf(g_upd.msg, sizeof(g_upd.msg), "%s", why); return -1; }
    if (run(JOB_DOWNLOAD, "download", NULL, by_policy) != 0) return -1;
    g_upd.state = U_DOWNLOADING;
    g_upd.sel = 0;
    if (!by_policy) {   /* the user's choice replaces an earlier "skip" or "pause" */
        int changed = g_upd.held[0] || !strcmp(g_upd.skipped, g_upd.latest);
        g_upd.held[0] = '\0';
        if (!strcmp(g_upd.skipped, g_upd.latest)) g_upd.skipped[0] = '\0';
        if (g_upd.snoozed[0]) { g_upd.snoozed[0] = '\0'; changed = 1; }
        if (changed) upd_seen_save();
    }
    return 0;
}

static void start_install(void) {
    const char *why = upd_guard(0);
    if (why) { snprintf(g_upd.msg, sizeof(g_upd.msg), "%s", why); return; }
    if (run(JOB_APPLY, "apply", g_upd.pkg, 0) == 0) g_upd.state = U_INSTALLING;
}

static void discard_partial(void) {
    char p[640];
    if (sys_live()) {
        snprintf(p, sizeof(p), "%.600s/updates/.partial", sys_data_root());
        unlink(p);
        snprintf(p, sizeof(p), "%.600s/updates/.partial.ver", sys_data_root());
        unlink(p);
    }
    snprintf(g_upd.held, sizeof(g_upd.held), "%s", g_upd.latest);   /* deleted on purpose: the policy must not fetch it again */
    upd_seen_save();
    upd_cache_load();
}

void upd_tick(app_ctx_t *ctx) {
    job_state_t j;
    job_get(&j);
    if (!j.finished || (j.kind != JOB_CHECK && j.kind != JOB_DOWNLOAD && j.kind != JOB_APPLY)) return;
    job_clear();
    int by_policy = g_upd.auto_job;
    g_upd.auto_job = 0;
    g_upd.sel = g_upd.later = 0;
    if (j.kind == JOB_CHECK) {
        char st[24];
        sys_kv(j.out, "state", st, sizeof(st));
        upd_cache_load();   /* a failed check leaves the last good answer in place */
        if (j.exit_code != 0 || !st[0] || !strcmp(st, "error")) {
            if (by_policy) return;   /* quiet: the policy tries again later */
            snprintf(g_upd.err, sizeof(g_upd.err), "%s", j.error[0] ? j.error : "Can't reach the update server");
            g_upd.err_retry = JOB_CHECK;
            g_upd.state = U_ERROR;
            return;
        }
        g_upd.scroll = 0;
        upd_announce(ctx);
    } else if (j.kind == JOB_DOWNLOAD) {
        upd_cache_load();   /* ready (package on the card), paused (.partial) or available */
        if (j.exit_code == 0 && !strncmp(j.result, "ready ", 6)) {
            if (!upd_visible() && !upd_snoozing()) {
                char m[96];
                snprintf(m, sizeof(m), "PocketOS %.20s is ready to install", g_upd.latest);
                shell_toast(ctx, m, 0);
            }
            sys_low_space_check(ctx);
        } else if (!j.cancelled && by_policy) {
            upd_policy_dl_failed();   /* no full re-download every 10 min on a bad checksum */
        } else if (!j.cancelled) {
            snprintf(g_upd.err, sizeof(g_upd.err), "%s", j.error[0] ? j.error : "The download stopped");
            g_upd.err_retry = JOB_DOWNLOAD;
            g_upd.state = U_ERROR;
            if (!upd_visible()) shell_toast(ctx, "Update download failed", 1);
        }
    } else if (j.exit_code == 0) {
        g_upd.state = U_INSTALLED;
        /* The next boot starts the new slot. Someone who has gone on to something else (a
         * game) is told, never restarted under their hands. */
        if (upd_visible()) shell_restart(ctx);
        else shell_toast(ctx, "Update installed: restart to finish", 0);
    } else {
        snprintf(g_upd.err, sizeof(g_upd.err), "%s", j.error[0] ? j.error : "Installing failed: nothing was changed");
        g_upd.err_retry = JOB_APPLY;
        g_upd.state = U_ERROR;
    }
}

void upd_open(void) {
    g_upd.open = 1;
    g_upd.sel = g_upd.scroll = g_upd.later = 0;
    g_upd.msg[0] = '\0';
    if (upd_fake_active()) { upd_fake_apply(); return; }
    job_state_t j;
    job_get(&j);
    if (j.running && j.kind == JOB_CHECK) g_upd.state = U_CHECKING;
    else if (j.running && j.kind == JOB_DOWNLOAD) g_upd.state = U_DOWNLOADING;
    else if (j.running && j.kind == JOB_APPLY) g_upd.state = U_INSTALLING;
    else upd_cache_load();   /* also finds a package copied to the card since */
}

int upd_keys(const char **lbl, int *st, int *act) {
    int n = 0;
#define K(l, s, a) do { lbl[n] = (l); st[n] = (s); act[n] = (a); ++n; } while (0)
    job_state_t j;
    if (g_upd.later) {
        K("Tomorrow", KEY_PRI, UA_DAY);
        K("Next week", KEY_MOD, UA_WEEK);
        K("Skip this version", KEY_MOD, UA_SKIP);
        return n;
    }
    switch (g_upd.state) {
    case U_IDLE:      K("Check for updates", KEY_PRI, UA_CHECK); break;
    case U_UPTODATE:  K("Check again", KEY_MOD, UA_CHECK); break;
    case U_AVAILABLE:
        K("Download", KEY_PRI, UA_DOWNLOAD);
        K("Later", KEY_ESC, UA_LATER);
        break;
    case U_DOWNLOADING:
        upd_job(&j);
        if (strcmp(j.stage, "verifying") != 0) K("Pause", KEY_MOD, UA_PAUSE);
        break;
    case U_PAUSED:
        K("Resume", KEY_PRI, UA_RESUME);
        K("Later", KEY_ESC, UA_LATER);
        K("Delete download", KEY_MOD, UA_DISCARD);
        break;
    case U_READY:     K("Install and restart", KEY_PRI, UA_INSTALL); K("Later", KEY_ESC, UA_LATER); break;
    case U_LOCAL:     K("Install and restart", KEY_PRI, UA_INSTALL); K("Check online", KEY_MOD, UA_CHECK); break;
    case U_INSTALLED: K("Restart now", KEY_PRI, UA_RESTART); break;
    case U_ERROR:
        if (g_upd.err_retry) K("Try again", KEY_PRI, UA_RETRY);
        K("Close", KEY_ESC, UA_CLOSE);
        break;
    case U_FLASH:     K("Close", KEY_ESC, UA_CLOSE); K("Skip this version", KEY_MOD, UA_SKIP); break;
    case U_NOWIFI:    K("Wi-Fi settings", KEY_PRI, UA_WIFI); K("Close", KEY_ESC, UA_CLOSE); break;
    default: break;
    }
#undef K
    return n;
}

int upd_on_action(app_ctx_t *ctx, input_action_t act) {
    const char *lbl[UPD_KEYS];
    int st[UPD_KEYS], ua[UPD_KEYS], n = upd_keys(lbl, st, ua);
    upd_t *u = &g_upd;
    if (act == ACT_BACK) {
        if (u->later) { u->later = u->sel = 0; return 1; }
        if (u->state == U_INSTALLING) return 1;   /* never leave a half-written slot behind the user's back */
        if (u->state == U_ERROR || u->state == U_NOWIFI) upd_cache_load();
        u->open = 0;
        return 0;
    }
    if (act == ACT_UP || act == ACT_DOWN) {   /* the notes scroll; the keys keep the focus */
        int step = pn_line(pn_body_px()) * 2;
        u->scroll += act == ACT_DOWN ? step : -step;
        if (u->scroll > u->scroll_max) u->scroll = u->scroll_max;
        if (u->scroll < 0) u->scroll = 0;
        return 1;
    }
    if (act == ACT_LEFT && u->sel > 0) { --u->sel; return 1; }
    if (act == ACT_RIGHT && u->sel < n - 1) { ++u->sel; return 1; }
    if (act != ACT_CONFIRM || n == 0) return 1;
    if (u->sel >= n) u->sel = n - 1;
    u->msg[0] = '\0';
    switch (ua[u->sel]) {
    case UA_CHECK:    upd_start_check(0); break;
    case UA_DOWNLOAD: case UA_RESUME: upd_start_download(0); break;
    case UA_PAUSE:    /* the user's pause holds until the user resumes: the policy leaves it alone */
        snprintf(u->held, sizeof(u->held), "%s", u->latest);
        upd_seen_save();
        job_cancel();
        break;
    case UA_DISCARD:  discard_partial(); u->sel = 0; break;
    case UA_INSTALL:  start_install(); break;
    case UA_SKIP:
        snprintf(u->skipped, sizeof(u->skipped), "%s", u->latest);
        upd_seen_save();
        shell_toast(ctx, "Skipped \xC2\xB7 it stays in updates if you change your mind", 0);
        u->open = 0;
        return 0;
    case UA_LATER:    u->later = 1; u->sel = 0; break;
    case UA_DAY: case UA_WEEK:
        upd_snooze(ua[u->sel] == UA_DAY ? 1 : 7);
        shell_toast(ctx, ua[u->sel] == UA_DAY ? "Ok \xC2\xB7 PocketOS reminds you tomorrow" : "Ok \xC2\xB7 PocketOS reminds you next week", 0);
        u->open = 0;
        return 0;
    case UA_CLOSE:
        if (u->state == U_FLASH) { u->open = 0; return 0; }
        upd_cache_load(); u->sel = 0; break;   /* back to what we knew before the error */
    case UA_WIFI:     upd_cache_load(); u->open = 0; settings_net_open_wifi(ctx); return 0;
    case UA_RESTART:  shell_restart(ctx); break;
    case UA_RETRY:
        if (u->err_retry == JOB_DOWNLOAD) { upd_cache_load(); upd_start_download(0); }
        else if (u->err_retry == JOB_APPLY) { upd_cache_load(); if (u->state == U_READY || u->state == U_LOCAL) start_install(); }
        else { upd_cache_load(); upd_start_check(0); }
        break;
    default: break;
    }
    return 1;
}
