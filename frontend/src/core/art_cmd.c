/* SPDX-License-Identifier: AGPL-3.0-only */
/* Short pocket-scraper commands: one slot running, one queued (core/art_cmd.h). */
#include "core/art_priv.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OUT_CAP  (64 * 1024)
#define MAX_ARG  24
#define ARG_LEN  512

typedef struct {
    int  tag, needs_lock, used;
    char args[MAX_ARG][ARG_LEN];
    int  nargs;
} cmd_req_t;

static cmd_req_t  g_queue;            /* waiting to start */
static cmd_req_t  g_cur;              /* running */
static art_proc_t g_proc = {0, -1, {0}, 0, -1, 0};
static char      *g_out;
static size_t     g_len;
static int        g_done_tag, g_done_code;

static void on_status(char *line, void *u) { (void)u; art_parse_status_line(line); }

static void on_line(char *line, void *u) {
    (void)u;
    if (!g_out) g_out = malloc(OUT_CAP);
    if (!g_out) return;
    size_t n = strlen(line);
    if (g_len + n + 2 > OUT_CAP) return;
    memcpy(g_out + g_len, line, n);
    g_len += n;
    g_out[g_len++] = '\n';
    g_out[g_len] = '\0';
}

int art_cmd_start(int tag, int needs_lock, const char *const *args) {
    cmd_req_t q;
    memset(&q, 0, sizeof(q));
    q.tag = tag;
    q.needs_lock = needs_lock;
    q.used = 1;
    for (int i = 0; args[i] && q.nargs < MAX_ARG; ++i) snprintf(q.args[q.nargs++], ARG_LEN, "%s", args[i]);
    if (g_done_tag == tag) { g_done_tag = 0; g_len = 0; }
    if (art_job_fake()) {             /* snapshot fixtures: answered at once */
        const char *a[MAX_ARG + 1];
        for (int i = 0; i < q.nargs; ++i) a[i] = q.args[i];
        a[q.nargs] = NULL;
        char *out = NULL;
        size_t len = 0;
        int code = 0;
        art_fake_cmd(tag, a, &out, &len, &code);
        if (!g_out) g_out = malloc(OUT_CAP);
        if (!g_out) return -1;
        g_len = len < OUT_CAP - 1 ? len : OUT_CAP - 1;
        if (out) memcpy(g_out, out, g_len);
        g_out[g_len] = '\0';
        free(out);
        g_done_tag = tag;
        g_done_code = code;
        return 0;
    }
    if (!art_proc_bin()) return -1;
    g_queue = q;
    return 0;
}

int art_cmd_busy(int tag) {
    if (g_queue.used && (!tag || g_queue.tag == tag)) return 1;
    return art_proc_alive(&g_proc) && (!tag || g_cur.tag == tag);
}

int art_cmd_status_running(void) { return art_cmd_busy(ART_CMD_STATUS); }

int art_cmd_take(int tag, int *code, const char **out, size_t *len) {
    if (!g_done_tag || g_done_tag != tag) return 0;
    if (code) *code = g_done_code;
    if (out) *out = g_out ? g_out : "";
    if (len) *len = g_len;
    g_done_tag = 0;
    return 1;
}

void art_cmd_cancel(int tag) {
    if (g_queue.used && g_queue.tag == tag) g_queue.used = 0;
    if (g_done_tag == tag) g_done_tag = 0;
}

/* Returns 1 while a queued edit waits for the batch to stop. */
int art_cmd_tick(int job_alive) {
    if (art_proc_alive(&g_proc) || g_proc.fd >= 0) {
        int status = g_cur.tag == ART_CMD_STATUS;
        if (art_proc_poll(&g_proc, status ? on_status : on_line, NULL)) {
            if (status) art_status_commit();
            else { g_done_tag = g_cur.tag; g_done_code = g_proc.exit; }
        }
        return g_queue.used && g_queue.needs_lock;
    }
    if (!g_queue.used) return 0;
    if (g_queue.needs_lock && job_alive) return 1;
    g_cur = g_queue;
    g_queue.used = 0;
    const char *a[MAX_ARG + 1];
    for (int i = 0; i < g_cur.nargs; ++i) a[i] = g_cur.args[i];
    a[g_cur.nargs] = NULL;
    char err[96];
    g_len = 0;
    if (g_cur.tag == ART_CMD_STATUS) art_status_begin();
    if (art_proc_spawn(&g_proc, a, err, sizeof(err)) != 0) {
        if (g_cur.tag == ART_CMD_STATUS) { g_art_sum.refreshing = 0; return 0; }
        g_done_tag = g_cur.tag;
        g_done_code = 127;
        on_line("fatal\t127\t", NULL);
        if (g_out && g_len) { g_len--; on_line(err, NULL); }
    }
    return 0;
}

void art_cmd_shutdown(void) {
    art_proc_stop_wait(&g_proc, SIGTERM, 500);
    free(g_out);
    g_out = NULL;
    g_len = 0;
}
