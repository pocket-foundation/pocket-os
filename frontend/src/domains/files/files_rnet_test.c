/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files -> network -> add / edit server -> "test connection": runs
 * `pocket-netfs test` in the background with the values typed in the form
 * (key=value on its stdin, never argv; nothing is saved) and keeps one status
 * line for the form: testing..., connected (N items in <folder>, or N shares
 * for an smb server without a share), or the
 * reason it failed (nf_why). B stops it (SIGTERM through nf_job_drop). In
 * snapshot mode nothing touches the network: a made-up success, or
 * POCKETOS_SNAP_TEST=fail | testing for the other states. */
#include "domains/files/files_priv.h"
#include "domains/files/files_netfs.h"
#include "core/dev_mode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    int state, roots;   /* NT_*; roots: smb without a share, the count is shares */
    unsigned ticket;
    char folder[160], text[200];
} g;

static void put_kv(char *o, size_t cap, const char *k, const char *v) {
    size_t l = strlen(o);
    snprintf(o + l, cap - l, "%s=%s\n", k, v);
}

static void set_ok(long n) {
    g.state = NT_OK;
    if (g.roots) { snprintf(g.text, sizeof(g.text), "Connected \xC2\xB7 %ld share%s", n, n == 1 ? "" : "s"); return; }
    snprintf(g.text, sizeof(g.text), "Connected \xC2\xB7 %ld item%s in %s", n, n == 1 ? "" : "s", g.folder);
}

static void set_fail(const char *why) {
    g.state = NT_FAIL;
    snprintf(g.text, sizeof(g.text), "Can't connect \xC2\xB7 %s", why);
}

void fs_ntest_start(const char *id, int smb, const char *host, const char *share, const char *user,
                    const char *pass, int keep) {
    fs_ntest_reset();
    g.roots = smb && !share[0];
    snprintf(g.folder, sizeof(g.folder), "%s", share[0] ? share : "the login folder");
    g.state = NT_RUN;
    snprintf(g.text, sizeof(g.text), "Testing connection\xE2\x80\xA6");
    if (dev_snapshot_active()) {   /* no network in snapshots */
        const char *m = getenv("POCKETOS_SNAP_TEST");
        m = m ? m : "";
        if (!strcmp(m, "fail")) set_fail(nf_why("auth"));
        else if (strcmp(m, "testing") != 0) set_ok(12);
        return;
    }
    char in[1024] = "";
    put_kv(in, sizeof(in), "proto", smb ? "smb" : "ftp");
    put_kv(in, sizeof(in), "host", host);
    put_kv(in, sizeof(in), "share", share);
    put_kv(in, sizeof(in), "user", user);
    if (keep && id && id[0]) { put_kv(in, sizeof(in), "id", id); put_kv(in, sizeof(in), "keep_password", "1"); }
    else put_kv(in, sizeof(in), "password", pass);
    const char *args[] = {"test", NULL};
    g.ticket = nf_job_start(args, NF_JOB_INPUT, in);
    volatile char *w = in;
    for (size_t i = 0; i < sizeof(in); ++i) w[i] = 0;
}

void fs_ntest_reset(void) {
    if (g.state == NT_RUN && !dev_snapshot_active() && nf_job_ticket() == g.ticket) nf_job_drop();
    g.state = NT_IDLE;
    g.text[0] = '\0';
}

int fs_ntest_state(void) { return g.state; }
const char *fs_ntest_text(void) { return g.text; }

void fs_ntest_tick(void) {
    if (g.state != NT_RUN || dev_snapshot_active()) return;
    if (nf_job_ticket() != g.ticket) { set_fail(nf_why("cancel")); return; }   /* replaced by another job */
    const char *text;
    int code;
    if (!nf_job_result(&text, &code)) return;
    char why[32] = "";
    long n = -1;
    for (const char *p = text; p && *p;) {
        if (!strncmp(p, "ok\t", 3)) n = strtol(p + 3, NULL, 10);
        else if (!strncmp(p, "err\t", 4)) { size_t k = strcspn(p + 4, "\t\n"); snprintf(why, sizeof(why), "%.*s", (int)k, p + 4); }
        const char *nl = strchr(p, '\n');
        p = nl ? nl + 1 : NULL;
    }
    nf_job_drop();
    if (n >= 0 && code == 0) set_ok(n);
    else set_fail(nf_why(why[0] ? why : code < 0 ? "nobin" : NULL));
}
