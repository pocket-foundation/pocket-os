/* SPDX-License-Identifier: AGPL-3.0-only */
/* POCKET_UPDATE_FAKE=<state>[,<extra>...] (snapshot mode only, like
 * POCKET_NET_FAKE): puts the updates panel, the row value and the "update
 * waiting" marks in one state without a feed or a helper.
 *   states: idle checking uptodate available skipped downloading verifying
 *           paused ready local installing error-check error-download
 *           error-install nowifi flash
 *   extras: rolledback (the last update did not start), updated (it did),
 *           remind ("later" was pressed), nospace (the card is too full), long (many long notes) */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_upd_priv.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/sys_notice.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *fake(void) {
    const char *f = dev_snapshot_active() ? getenv("POCKET_UPDATE_FAKE") : NULL;
    return (f && f[0]) ? f : NULL;
}
static int has(const char *w) { const char *f = fake(); return f && strstr(f, w) != NULL; }

int upd_fake_active(void) { return fake() != NULL; }

int upd_fake_job(job_state_t *out) {
    if (!fake()) return 0;
    memset(out, 0, sizeof(*out));
    if (has("downloading")) {
        out->kind = JOB_DOWNLOAD; out->running = 1; out->done = 131LL << 20; out->total = 312LL * 1000 * 1000;
        snprintf(out->stage, sizeof(out->stage), "downloading");
    } else if (has("verifying")) {
        out->kind = JOB_DOWNLOAD; out->running = 1;
        snprintf(out->stage, sizeof(out->stage), "verifying");
    } else if (has("installing")) {
        out->kind = JOB_APPLY; out->running = 1; out->done = 150LL << 20; out->total = 256LL << 20;
        snprintf(out->stage, sizeof(out->stage), "writing");
    } else if (has("checking")) {
        out->kind = JOB_CHECK; out->running = 1;
    }
    return 1;
}

void upd_fake_apply(void) {
    static const struct { const char *word; int state; } MAP[] = {
        {"idle", U_IDLE}, {"checking", U_CHECKING}, {"uptodate", U_UPTODATE}, {"available", U_AVAILABLE},
        {"skipped", U_AVAILABLE}, {"downloading", U_DOWNLOADING}, {"verifying", U_DOWNLOADING}, {"paused", U_PAUSED},
        {"ready", U_READY}, {"local", U_LOCAL}, {"installing", U_INSTALLING}, {"error-", U_ERROR}, {"nowifi", U_NOWIFI}, {"flash", U_FLASH},
    };
    static const char *const NOTES[] = {
        "automatic updates: PocketOS can look for a new version once a day while wi-fi is already on",
        "pause and resume a download, and keep playing while it runs",
        "faster game art downloads and clean names for arcade games",
        "the lock screen can show one of your photos",
        "fixes: a video that stopped at screen off, wi-fi that forgot its network after sleep",
        "new low battery lights: red, amber, dim or off",
        "the web companion uploads whole folders and shows free space on the card",
        "reader: remembers the page of every book, even across cards",
    };
    upd_t *u = &g_upd;
    if (!fake()) return;
    u->state = U_IDLE;
    for (size_t i = 0; i < sizeof(MAP) / sizeof(MAP[0]); ++i) if (has(MAP[i].word)) u->state = MAP[i].state;
    snprintf(u->latest, sizeof(u->latest), "1.4.0");
    u->size = 312LL * 1000 * 1000;
    u->partial = u->state == U_PAUSED ? 131LL << 20 : 0;
    u->checked = clock_now() - (has("uptodate") ? 3 * 86400 : 5400);
    u->nnotes = u->state == U_LOCAL ? 0 : (has("long") ? 8 : 4);
    for (int i = 0; i < u->nnotes; ++i) snprintf(u->notes[i], sizeof(u->notes[0]), "%s", NOTES[i]);
    snprintf(u->pkg, sizeof(u->pkg), "%.400s/updates/pocketos-tui-brick-pro-1.4.0.update.tar", sys_data_root());
    snprintf(u->skipped, sizeof(u->skipped), "%s", has("skipped") ? "1.4.0" : "");
    u->later = has("remind");
    u->snoozed[0] = '\0';
    u->last_result[0] = u->last_ver[0] = u->last_from[0] = '\0';
    if (has("rolledback") || has("updated")) {
        snprintf(u->last_result, sizeof(u->last_result), "%s", has("updated") ? "ok" : "failed");
        snprintf(u->last_ver, sizeof(u->last_ver), "%s", has("updated") ? sys_version() : "1.4.0");
        snprintf(u->last_from, sizeof(u->last_from), "%s", has("updated") ? "1.2.0" : sys_version());
        u->last_when = clock_now() - 2 * 86400;
    }
    if (u->state == U_ERROR) {
        u->err_retry = has("error-download") ? JOB_DOWNLOAD : has("error-install") ? JOB_APPLY : JOB_CHECK;
        snprintf(u->err, sizeof(u->err), "%s", has("error-download") ? "download stopped: check wi-fi and try again"
                 : has("error-install") ? "the new system did not verify: nothing was changed" : "can't reach the update server");
    }
    int wait = u->state == U_READY || u->state == U_LOCAL ||
               ((u->state == U_AVAILABLE || u->state == U_PAUSED) && !has("skipped"));
    sys_notice_set(SYS_NOTICE_UPDATE, wait);
}
