/* SPDX-License-Identifier: AGPL-3.0-only */
/* The account at retroachievements.org: the file on the card and signing in (achv_account.h). */
#define _POSIX_C_SOURCE 200809L
#include "core/achv_account.h"
#include "core/achv_net.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "core/job1.h"
#include "rc_api_user.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static achv_acc_t   g_a;
static int          g_read;
static SDL_SpinLock g_lk;

const char *achv_dir(void) {
    static char d[560];
    if (d[0]) return d;
    const char *root = getenv("POCKET_FILES_ROOT");
    char b[560];
    snprintf(b, sizeof(b), "%.500s/.pocketos", root && root[0] ? root : "/mnt/SD1");
    mkdir(b, 0755);
    snprintf(d, sizeof(d), "%.500s/.pocketos/achievements", root && root[0] ? root : "/mnt/SD1");
    mkdir(d, 0755);
    return d;
}

static void file_of(char *out, size_t cap) { snprintf(out, cap, "%s/account", achv_dir()); }

static void read_file(achv_acc_t *a) {
    char p[640], line[160], v[128];
    memset(a, 0, sizeof(*a));
    file_of(p, sizeof(p));
    FILE *f = fopen(p, "re");
    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (sscanf(line, "user=%127[^\n]", v) == 1) str_copy(a->user, sizeof(a->user), v);
        else if (sscanf(line, "key=%127[^\n]", v) == 1) str_copy(a->token, sizeof(a->token), v);
        else if (sscanf(line, "points=%d", &a->points) != 1 && sscanf(line, "quiet=%d", &a->quiet) != 1) (void)sscanf(line, "old=%d", &a->old);
    }
    if (f) fclose(f);
    if (!a->token[0]) a->user[0] = '\0';
}

static void write_file(const achv_acc_t *a) {
    char p[640], b[320];
    file_of(p, sizeof(p));
    int n = snprintf(b, sizeof(b), "user=%s\nkey=%s\npoints=%d\nquiet=%d\nold=%d\n", a->user, a->token, a->points, a->quiet, a->old);
    if (fsx_write(p, b, (size_t)n, NULL, 0, 1) == 0) chmod(p, 0600);
}

achv_acc_t achv_acc(void) {
    SDL_AtomicLock(&g_lk);
    if (!g_read) { read_file(&g_a); g_read = 1; }
    achv_acc_t a = g_a;
    SDL_AtomicUnlock(&g_lk);
    return a;
}

static void put(const achv_acc_t *a) {
    SDL_AtomicLock(&g_lk);
    g_a = *a; g_read = 1;
    SDL_AtomicUnlock(&g_lk);
    write_file(a);
}

void achv_acc_points(int points) { achv_acc_t a = achv_acc(); if (a.user[0] && a.points != points) { a.points = points; put(&a); } }
void achv_acc_quiet(int quiet) { achv_acc_t a = achv_acc(); a.quiet = quiet; if (a.user[0]) put(&a); }
void achv_acc_old(void) { achv_acc_t a = achv_acc(); if (a.user[0] && !a.old) { a.old = 1; put(&a); } }

void achv_acc_forget(void) {
    char p[640];
    SDL_AtomicLock(&g_lk);
    memset(&g_a, 0, sizeof(g_a)); g_read = 1;
    SDL_AtomicUnlock(&g_lk);
    file_of(p, sizeof(p));
    unlink(p);
}

/* ---- signing in ---- */

typedef struct { int send; char user[64], pw[96], err[96]; } login_t;

static void login(login_t *j) {
    rc_api_login_request_t q = {.username = j->user, .password = j->pw};
    rc_api_host_t host = {achv_host(), NULL};
    rc_api_request_t r;
    rc_api_login_response_t a;
    char *b = NULL;
    size_t n = 0;
    achv_agent(NULL, NULL);
    int status = rc_api_init_login_request_hosted(&r, &q, host.host ? &host : NULL) == RC_OK ? achv_http(r.url, r.post_data, &b, &n) : 0;
    rc_api_destroy_request(&r);
    memset(j->pw, 0, sizeof(j->pw));
    if (status <= 0) { snprintf(j->err, sizeof(j->err), "No answer from the site. Is Wi-Fi on?"); return; }
    rc_api_server_response_t s = {b ? b : "", n, status};
    int rc = rc_api_process_login_server_response(&a, &s);
    if (rc == RC_OK && a.response.succeeded && a.username && a.api_token) {
        achv_acc_t me = {.points = (int)(a.score + a.score_softcore), .quiet = achv_acc().quiet};
        str_copy(me.user, sizeof(me.user), a.username);
        str_copy(me.token, sizeof(me.token), a.api_token);
        put(&me);
    } else if (status == 401 || status == 403 || rc == RC_INVALID_CREDENTIALS || rc == RC_ACCESS_DENIED) snprintf(j->err, sizeof(j->err), "That name or password is not right.");
    else if (status == 429) snprintf(j->err, sizeof(j->err), "Too many tries. Wait a minute.");
    else if (a.response.error_message && a.response.error_message[0]) snprintf(j->err, sizeof(j->err), "%.90s", a.response.error_message);
    else snprintf(j->err, sizeof(j->err), "The site can't sign you in now. Try later.");
    rc_api_destroy_login_response(&a);
    if (b) memset(b, 0, n);
    free(b);
}

static void run(void *p) {
    login_t *j = p;
    if (!j->send) login(j);
    if (!j->err[0]) achv_unsent_send();
}

static job1_t W = {.name = "achv-login", .stack = 1 << 18, .size = sizeof(login_t), .run = run};
static int g_login;

int achv_login(const char *user, const char *password) {
    login_t j = {0};
    if (dev_snapshot_active() && !achv_host()) return -1;
    job1_take(&W, NULL);   /* a send that ended */
    str_copy(j.user, sizeof(j.user), user);
    str_copy(j.pw, sizeof(j.pw), password);
    int rc = job1_submit(&W, &j);
    memset(&j, 0, sizeof(j));
    g_login = rc == 0;
    return rc;
}

int achv_login_busy(void) { return g_login; }

int achv_login_done(char *err, size_t cap) {
    login_t j;
    if (!g_login || !job1_take(&W, &j)) return 0;
    g_login = 0;
    snprintf(err, cap, "%s", j.err);
    return 1;
}

void achv_send_waiting(void) {
    login_t j = {.send = 1};
    if (g_login || (dev_snapshot_active() && !achv_host()) || achv_unsent_count() <= 0) return;
    job1_take(&W, NULL);
    job1_submit(&W, &j);
}
