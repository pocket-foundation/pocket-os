/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Network transfers (XF_GET / XF_PUT) on the transfer worker thread: runs
 * `pocket-netfs get|put` and turns its lines (daemons/pocket-netfs/src/xfer.rs)
 * into the usual status, so the progress panel, the name-clash dialog, cancel
 * and the results sheet are the same as for a copy on the card. Cancel sends
 * SIGTERM (the helper deletes the half-written file), then SIGKILL after 5 s.
 * Snapshot mode passes --dry-run: the server is read, nothing is written. */
#include "domains/files/files_xfer_int.h"
#include "domains/files/files_netfs.h"
#include "core/dev_mode.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int split(char *line, char **f, int max) {
    int n = 0;
    for (char *p = line; n < max;) {
        f[n++] = p;
        char *t = strchr(p, '\t');
        if (!t) break;
        *t = '\0';
        p = t + 1;
    }
    return n;
}

static long long num(const char *s) { return s ? strtoll(s, NULL, 10) : 0; }

typedef struct { long long bytes; int files; int to_child; } net_run_t;

static void on_line(xf_job_t *j, net_run_t *nr, char *line) {
    char *f[6];
    int n = split(line, f, 6);
    if (!strcmp(f[0], "plan") && n >= 3) {
        SDL_LockMutex(j->mu);
        j->st.files_total = (int)num(f[1]);
        j->st.bytes_total = num(f[2]);
        j->st.state = XS_RUN;
        j->tick_t = SDL_GetTicks();
        j->tick_b = 0;
        SDL_UnlockMutex(j->mu);
    } else if (!strcmp(f[0], "file") && n >= 2) {
        xf_progress(j, 0, 0, f[1]);
    } else if (!strcmp(f[0], "prog") && n >= 3) {
        long long b = num(f[1]);
        int fl = (int)num(f[2]);
        xf_progress(j, b - nr->bytes, fl - nr->files, NULL);
        nr->bytes = b; nr->files = fl;
    } else if (!strcmp(f[0], "ask") && n >= 3) {
        xf_choice_t c = xf_ask(j, f[1], f[2][0] == '1');
        const char *ans = c == XC_REPLACE ? "replace\n" : c == XC_KEEP ? "keep\n" : "skip\n";
        if (nr->to_child >= 0 && write(nr->to_child, ans, strlen(ans)) < 0) { /* the helper is gone: EOF says skip */ }
    } else if (!strcmp(f[0], "ferr") && n >= 3) {
        xf_err(j, f[1], nf_why(f[2]));
    } else if (!strcmp(f[0], "done") && n >= 2) {
        SDL_LockMutex(j->mu);
        j->st.ok = (int)num(f[1]);
        SDL_UnlockMutex(j->mu);
    } else if (!strcmp(f[0], "err") && n >= 2) {
        SDL_LockMutex(j->mu);
        if (!strcmp(f[1], "nospace") && n >= 4) {
            j->st.fatal = XE_NOSPACE;
            j->st.need = num(f[2]);
            j->st.avail = num(f[3]);
        } else if (strcmp(f[1], "cancel") != 0) {
            j->st.fatal = XE_NET;
            snprintf(j->st.why, sizeof(j->st.why), "%s", nf_why(f[1]));
        }
        SDL_UnlockMutex(j->mu);
    }
}

void xf_net_run(xf_job_t *j) {
    const char **args = malloc(((size_t)j->n + 8) * sizeof(*args));   /* every selected item: none is dropped */
    int a = 0;
    if (!args) { SDL_LockMutex(j->mu); j->st.fatal = XE_START; SDL_UnlockMutex(j->mu); return; }
    args[a++] = j->st.op == XF_PUT ? "put" : "get";
    args[a++] = j->srv;
    args[a++] = j->src_dir;
    args[a++] = j->dst_dir;
    if (j->st.dry) args[a++] = "--dry-run";
    args[a++] = "--";
    int first = a;
    for (int i = 0; i < j->n; ++i) args[a++] = j->names[i];
    args[a] = NULL;
    if (a == first) { free(args); return; }
    net_run_t nr = {0, 0, -1};
    int out = -1;
    pid_t pid = nf_spawn(args, &nr.to_child, &out);
    free(args);
    if (pid < 0) {
        SDL_LockMutex(j->mu);
        j->st.fatal = XE_NET;
        snprintf(j->st.why, sizeof(j->st.why), "%s", nf_why("nobin"));
        SDL_UnlockMutex(j->mu);
        return;
    }
    char line[1024];
    size_t len = 0;
    Uint32 term_at = 0;
    int sig = 0;   /* 0 none, 1 SIGTERM sent, 2 SIGKILL sent */
    for (;;) {
        if (sig == 0 && xf_cancelled(j)) { kill(pid, SIGTERM); term_at = SDL_GetTicks(); sig = 1; }
        if (sig == 1 && SDL_GetTicks() - term_at > 5000) { kill(pid, SIGKILL); sig = 2; }
        struct pollfd p = {out, POLLIN, 0};
        int pr = poll(&p, 1, 200);
        if (pr < 0 && errno == EINTR) continue;
        if (pr <= 0) continue;
        char buf[1024];
        ssize_t k = read(out, buf, sizeof(buf));
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) break;
        for (ssize_t i = 0; i < k; ++i) {
            if (buf[i] == '\n') { line[len] = '\0'; on_line(j, &nr, line); len = 0; }
            else if (len + 1 < sizeof(line)) line[len++] = buf[i];
        }
    }
    close(out);
    close(nr.to_child);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    int code = WIFEXITED(st) ? WEXITSTATUS(st) : 130;
    SDL_LockMutex(j->mu);
    if (code != 0 && code != 130 && !j->st.fatal && j->st.nerr == 0 && j->st.ok == 0) {
        j->st.fatal = XE_NET;
        snprintf(j->st.why, sizeof(j->st.why), "%s", nf_why(NULL));
    }
    SDL_UnlockMutex(j->mu);
}
