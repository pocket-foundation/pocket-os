/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files -> network -> "find on this network": the nearby list. A starts one
 * `pocket-netfs discover` (about 4 s: mDNS, WS-Discovery, NetBIOS); rows
 * appear as its lines arrive (the job worker wakes the main loop per line,
 * nothing polls). B stops it at once (SIGTERM) and returns to the saved
 * servers with their cursor kept. Results are not kept between visits and a
 * search never repeats by itself. Picking a row opens the add form filled in,
 * or connects when that server is already saved. Drawing: files_rnet_draw.c. */
#include "domains/files/files_priv.h"
#include "domains/files/files_netfs.h"
#include "core/dev_mode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

nf_found_t fs_dc_list[NF_MAX_FOUND];
int  fs_dc_n, fs_dc_sel, fs_dc_state, fs_dc_key;
int  fs_dc_nrows, fs_dc_ask = -1, fs_dc_ask_key;
char fs_dc_why[128];
static int g_row[NF_MAX_FOUND][2];   /* per host row: smb (or only) entry, ftp entry or -1 */
static unsigned g_ticket;
static size_t g_off;
static int g_ok;

int fs_disc_on(void) { return fs_dc_state != DISC_OFF; }

int fs_disc_rows(void) { return fs_dc_nrows + (fs_dc_state == DISC_DONE && fs_dc_nrows > 0); }

int fs_disc_row(int row, int *ftp) {
    *ftp = (row >= 0 && row < fs_dc_nrows) ? g_row[row][1] : -1;
    return (row >= 0 && row < fs_dc_nrows) ? g_row[row][0] : -1;
}

/* Rows in order of first answer, so the focused row never moves. */
static void rebuild_rows(void) {
    fs_dc_nrows = 0;
    for (int i = 0; i < fs_dc_n; ++i) {
        int r = 0;
        while (r < fs_dc_nrows && strcmp(fs_dc_list[g_row[r][0]].ip, fs_dc_list[i].ip) != 0) ++r;
        if (r == fs_dc_nrows) { g_row[r][0] = i; g_row[r][1] = -1; fs_dc_nrows++; continue; }
        int first = g_row[r][0];
        if (!strcmp(fs_dc_list[i].proto, "ftp")) g_row[r][1] = i;
        else { g_row[r][0] = i; g_row[r][1] = first; }   /* smb leads */
    }
}

/* A saved server at the same address (or name) and port, else -1. */
int fs_disc_saved(const nf_found_t *f) {
    for (int i = 0; i < fs_rn_n; ++i) {
        const nf_server_t *s = &fs_rn_list[i];
        if (strcmp(s->proto, f->proto) != 0) continue;
        char h[128];
        snprintf(h, sizeof(h), "%s", s->host);
        int port = !strcmp(f->proto, "ftp") ? 21 : 445;
        char *c = strchr(h, ':');
        if (c && !strchr(c + 1, ':')) { *c = '\0'; port = atoi(c + 1); }
        size_t l = strlen(h);
        if (l > 6 && !strcasecmp(h + l - 6, ".local")) h[l - 6] = '\0';
        if (port == f->port && (!strcasecmp(h, f->ip) || !strcasecmp(h, f->name))) return i;
    }
    return -1;
}

static void add(const char *proto, const char *ip, int port, const char *name, const char *kind) {
    int i = 0;
    while (i < fs_dc_n && !(strcmp(fs_dc_list[i].proto, proto) == 0 && strcmp(fs_dc_list[i].ip, ip) == 0)) ++i;
    if (i == fs_dc_n) {   /* new host: appended, so the focused row never moves */
        if (fs_dc_n >= NF_MAX_FOUND) return;
        ++fs_dc_n;
    }
    nf_found_t *f = &fs_dc_list[i];
    str_copy(f->proto, sizeof(f->proto), proto);
    str_copy(f->ip, sizeof(f->ip), ip);
    str_copy(f->name, sizeof(f->name), name[0] ? name : ip);
    str_copy(f->kind, sizeof(f->kind), kind);
    f->port = port;
    rebuild_rows();
}

static void line(char *l) {
    char *f[6];
    int n = 0;
    for (char *p = l; n < 6;) {
        f[n++] = p;
        char *t = strchr(p, '\t');
        if (!t) break;
        *t = '\0'; p = t + 1;
    }
    if (!strcmp(f[0], "srv") && n >= 5 && (!strcmp(f[1], "smb") || !strcmp(f[1], "ftp")))
        add(f[1], f[2], atoi(f[3]), f[4], n >= 6 ? f[5] : "");
    else if (!strcmp(f[0], "ok")) g_ok = 1;
    else if (!strcmp(f[0], "err") && n >= 2 && strcmp(f[1], "cancel") != 0)
        str_copy(fs_dc_why, sizeof(fs_dc_why), !strcmp(f[1], "unreachable")
                 ? "This handheld isn't on a network right now" : nf_why(f[1]));
}

static void read_lines(void) {
    char buf[4096];
    size_t k;
    while ((k = nf_job_read(g_off, buf, sizeof(buf))) > 0) {
        g_off += k;
        for (char *p = buf, *nl; (nl = strchr(p, '\n')) != NULL; p = nl + 1) { *nl = '\0'; line(p); }
    }
}

/* Snapshot mode never touches the network: a fixed answer, or the state named
 * by POCKETOS_SNAP_DISC (searching | empty | fail). */
static void fake(void) {
    const char *m = getenv("POCKETOS_SNAP_DISC");
    m = m ? m : "";
    if (!strcmp(m, "fail")) {
        fs_dc_state = DISC_FAIL;
        str_copy(fs_dc_why, sizeof(fs_dc_why), "This handheld isn't on a network right now");
        return;
    }
    if (!strcmp(m, "empty")) { fs_dc_state = DISC_DONE; return; }
    add("smb", "192.168.1.28", 445, "Anna's MacBook Pro", "mac");
    add("smb", "192.168.1.40", 445, "DiskStation", "nas");
    if (!strcmp(m, "searching")) return;
    add("ftp", "192.168.1.40", 21, "DiskStation", "nas");
    add("smb", "192.168.1.33", 445, "DESKTOP-7Q2K", "windows");
    add("smb", "192.168.1.15", 445, "ANNA-UBUNTU", "");
    fs_dc_state = DISC_DONE;
}

void fs_disc_start(void) {
    memset(fs_dc_list, 0, sizeof(fs_dc_list));
    fs_dc_n = fs_dc_nrows = fs_dc_sel = fs_dc_key = 0;
    fs_dc_ask = -1;
    fs_dc_why[0] = '\0';
    g_off = 0; g_ok = 0;
    fs_dc_state = DISC_SEARCH;
    if (dev_snapshot_active()) { fake(); return; }
    const char *args[] = {"discover", NULL};
    g_ticket = nf_job_start(args, NF_JOB_LINES, NULL);
}

static void stop(void) {
    if (fs_dc_state == DISC_SEARCH && nf_job_ticket() == g_ticket) nf_job_drop();   /* SIGTERM */
    if (fs_dc_state == DISC_SEARCH) fs_dc_state = DISC_DONE;
}

void fs_disc_close(void) {
    stop();
    fs_dc_state = DISC_OFF;
    fs_dc_n = fs_dc_nrows = 0;
    fs_dc_ask = -1;
}

void fs_disc_tick(app_ctx_t *ctx) {
    (void)ctx;
    if (fs_dc_state != DISC_SEARCH || dev_snapshot_active()) return;
    if (nf_job_ticket() != g_ticket) { fs_dc_state = DISC_DONE; return; }   /* another job replaced it */
    const char *text;
    int code, done = nf_job_result(&text, &code);
    read_lines();   /* after the done check: a finished job's last lines are read too */
    if (!done) return;
    nf_job_drop();
    (void)text; (void)code;   /* every line, err included, came through read_lines() */
    if (!g_ok && !fs_dc_why[0]) str_copy(fs_dc_why, sizeof(fs_dc_why), "The search stopped before it finished");
    fs_dc_state = g_ok || fs_dc_n > 0 ? DISC_DONE : DISC_FAIL;
}

static void pick(app_ctx_t *ctx, int i) {
    const nf_found_t *f = &fs_dc_list[i];
    int s = fs_disc_saved(f);
    if (s >= 0) {   /* already saved: connect to it, no duplicate */
        fs_disc_close();
        fs_rn_sel = s;
        fs_rnet_connect(s);
        return;
    }
    if (fs_rn_n >= NF_MAX_SERVERS) { shell_toast(ctx, "The list is full: forget a server first", 1); return; }
    stop();   /* the form takes over; what was found stays listed behind it */
    char host[40];
    int def = !strcmp(f->proto, "ftp") ? 21 : 445;
    if (f->port && f->port != def) snprintf(host, sizeof(host), "%s:%d", f->ip, f->port);
    else snprintf(host, sizeof(host), "%s", f->ip);
    fs_form_open_found(!strcmp(f->proto, "smb"), f->name, host);
}

void fs_disc_action(app_ctx_t *ctx, input_action_t act) {
    if (fs_dc_ask >= 0) {   /* smb or ftp for a host that has both */
        int ftp, smb = fs_disc_row(fs_dc_ask, &ftp);
        if (act == ACT_BACK) fs_dc_ask = -1;
        else if (act == ACT_LEFT || act == ACT_RIGHT) fs_dc_ask_key = !fs_dc_ask_key;
        else if (act == ACT_CONFIRM) { fs_dc_ask = -1; pick(ctx, fs_dc_ask_key && ftp >= 0 ? ftp : smb); }
        return;
    }
    if (act == ACT_BACK) { fs_disc_close(); return; }
    if (!fs_rn_wifi_ok()) {   /* wi-fi went off: the gate is on screen */
        if (act == ACT_CONFIRM) { fs_disc_close(); fs_form_wifi(ctx); }
        return;
    }
    if (fs_dc_state == DISC_FAIL) { if (act == ACT_CONFIRM) fs_disc_start(); return; }
    if (fs_dc_state == DISC_DONE && fs_dc_nrows == 0) {   /* two keys: search again | add by address */
        if (act == ACT_LEFT || act == ACT_RIGHT) fs_dc_key = !fs_dc_key;
        else if (act == ACT_CONFIRM) {
            if (fs_dc_key == 0) fs_disc_start();
            else if (fs_rn_n >= NF_MAX_SERVERS) shell_toast(ctx, "The list is full: forget a server first", 1);
            else fs_form_open(NULL);
        }
        return;
    }
    int n = fs_disc_rows();
    if (n <= 0) return;
    if (act == ACT_UP)   { fs_dc_sel = (fs_dc_sel + n - 1) % n; return; }
    if (act == ACT_DOWN) { fs_dc_sel = (fs_dc_sel + 1) % n; return; }
    if (act != ACT_CONFIRM) return;
    if (fs_dc_sel >= fs_dc_nrows) { fs_disc_start(); return; }   /* "search again" */
    int ftp, smb = fs_disc_row(fs_dc_sel, &ftp);
    if (ftp >= 0) { fs_dc_ask = fs_dc_sel; fs_dc_ask_key = 0; return; }
    pick(ctx, smb);
}

const char *fs_disc_hint(void) {
    if (fs_dc_state == DISC_FAIL) return "[A] Try Again   [B] Back";
    if (fs_dc_state == DISC_DONE && fs_dc_nrows == 0) return "[Left/Right] Move   [A] Choose   [B] Back";
    const char *back = fs_dc_state == DISC_SEARCH ? "[B] Stop" : "[B] Back";
    static char h[64];
    if (fs_dc_ask >= 0) return "[Left/Right] Move   [A] Open   [B] Cancel";
    if (fs_dc_nrows == 0) return back;
    int ftp, smb = fs_disc_row(fs_dc_sel, &ftp);
    if (fs_dc_sel >= fs_dc_nrows) snprintf(h, sizeof(h), "[A] Search Again   %s", back);
    else if (ftp >= 0) snprintf(h, sizeof(h), "[A] Choose   %s", back);
    else snprintf(h, sizeof(h), "[A] %s   %s", fs_disc_saved(&fs_dc_list[smb]) >= 0 ? "Connect" : "Add", back);
    return h;
}
