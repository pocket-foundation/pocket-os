/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* pocket-netfs process helpers (files_netfs.h): spawn with pipes, a blocking
 * run for quick commands (save / forget), one background job for listings,
 * stream starts, share lists and discovery (read line by line), and the
 * stream bridge's lifetime. */
#include "domains/files/files_netfs.h"
#include "core/launcher.h"
#include "core/prefs.h"
#include "core/wake.h"
#include "core/fsx.h"

#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;


static nf_server_t g_srv[NF_MAX_SERVERS];
static int g_nsrv;

const char *nf_bin(void) {
    static const char *c[] = {NULL, "/usr/bin/pocket-netfs", "../daemons/pocket-netfs/target/release/pocket-netfs"};
    c[0] = getenv("POCKET_NETFS");
    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); ++i)
        if (c[i] && c[i][0] && access(c[i], X_OK) == 0) return c[i];
    return NULL;
}

void nf_conf_path(char *out, size_t cap) {
    const char *e = getenv("POCKET_NETFS_CONF");
    if (e && e[0]) { snprintf(out, cap, "%s", e); return; }
    char d[512];
    prefs_dir(d, sizeof(d));
    snprintf(out, cap, "%s/netfs.conf", d[0] ? d : "/tmp");
    setenv("POCKET_NETFS_CONF", out, 0);   /* the helper reads the same file */
}

static void field(char *dst, size_t cap, char **p) {
    char *s = *p ? *p : (char *)"", *t = strchr(s, '\t');
    if (t) { *t = '\0'; *p = t + 1; } else *p = NULL;
    snprintf(dst, cap, "%s", s);
}

int nf_load(nf_server_t *out, int max) {
    char path[600], line[1024];
    nf_conf_path(path, sizeof(path));
    g_nsrv = 0;
    FILE *f = fopen(path, "r");
    if (f) {
        while (g_nsrv < NF_MAX_SERVERS && fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (strncmp(line, "server=", 7) != 0) continue;
            char *p = line + 7, secret[8];
            nf_server_t *s = &g_srv[g_nsrv];
            memset(s, 0, sizeof(*s));
            field(s->id, sizeof(s->id), &p); field(s->proto, sizeof(s->proto), &p);
            field(s->name, sizeof(s->name), &p); field(s->host, sizeof(s->host), &p);
            field(s->share, sizeof(s->share), &p); field(s->user, sizeof(s->user), &p);
            if (!p) continue;   /* short line */
            field(secret, sizeof(secret), &p);   /* only "is there one": the blob stays in the file */
            s->has_pw = secret[0] != '\0';
            if (s->id[0]) ++g_nsrv;
        }
        fclose(f);
    }
    int n = g_nsrv < max ? g_nsrv : max;
    if (out && n > 0) memcpy(out, g_srv, (size_t)n * sizeof(*out));
    return n;
}

const nf_server_t *nf_find(const char *id) {
    for (int i = 0; id && i < g_nsrv; ++i) if (!strcmp(g_srv[i].id, id)) return &g_srv[i];
    return NULL;
}

pid_t nf_spawn(const char *const *args, int *to_child, int *from_child) {
    const char *bin = nf_bin();
    if (!bin) return -1;
    char conf[600];
    nf_conf_path(conf, sizeof(conf));
    int in[2], out[2], ac = 0, na = 0;
    while (args[na]) ++na;
    const char **argv = malloc(((size_t)na + 2) * sizeof(*argv));
    if (!argv) return -1;
    argv[ac++] = bin;
    for (int i = 0; i < na; ++i) argv[ac++] = args[i];
    argv[ac] = NULL;
    if (fsx_pipe(in) != 0) { free(argv); return -1; }
    if (fsx_pipe(out) != 0) { close(in[0]); close(in[1]); free(argv); return -1; }
    char logp[320];
    const char *run = launcher_run_dir();
    snprintf(logp, sizeof(logp), "%s/pocket-netfs.log", run ? run : "/tmp");
    posix_spawn_file_actions_t fa;
    posix_spawnattr_t at;
    posix_spawn_file_actions_init(&fa);
    posix_spawnattr_init(&at);
    posix_spawn_file_actions_adddup2(&fa, in[0], 0);
    posix_spawn_file_actions_adddup2(&fa, out[1], 1);
    posix_spawn_file_actions_addopen(&fa, 2, logp, O_WRONLY | O_CREAT | O_APPEND, 0644);
    sigset_t none, def;
    sigemptyset(&none);
    sigemptyset(&def);
    sigaddset(&def, SIGPIPE); sigaddset(&def, SIGTERM); sigaddset(&def, SIGINT); sigaddset(&def, SIGCHLD);
    posix_spawnattr_setsigmask(&at, &none);
    posix_spawnattr_setsigdefault(&at, &def);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    pid_t pid = 0;
    int rc = posix_spawn(&pid, bin, &fa, &at, (char *const *)argv, environ);
    free(argv);
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    close(in[0]);
    close(out[1]);
    if (rc != 0) { close(in[1]); close(out[0]); return -1; }
    *to_child = in[1];
    *from_child = out[0];
    return pid;
}

static int exit_code(int st) { return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0); }

int nf_run(const char *const *args, const char *input, char *out, size_t cap) {
    int w, r;
    pid_t pid = nf_spawn(args, &w, &r);
    if (pid < 0) return -1;
    for (size_t off = 0, n = input ? strlen(input) : 0; off < n;) {
        ssize_t k = write(w, input + off, n - off);
        if (k > 0) off += (size_t)k;
        else if (k < 0 && errno == EINTR) continue;
        else break;
    }
    close(w);
    size_t len = 0;
    char buf[512];
    for (;;) {
        ssize_t k = read(r, buf, sizeof(buf));
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) break;
        for (ssize_t i = 0; i < k && out && len + 1 < cap; ++i) out[len++] = buf[i];
    }
    if (out && cap) out[len] = '\0';
    close(r);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return exit_code(st);
}

/* ---- background job ---- */
typedef struct {
    pid_t pid;
    int in_fd, out_fd, serve, done, code;
    unsigned ticket;
    char *buf;
    size_t len, cap;
} nf_job;

static SDL_mutex *g_mu;
static nf_job *g_cur;
static struct { pid_t pid; int in_fd, out_fd; } g_bridge = {0, -1, -1};
static pid_t g_reap[8];
static unsigned g_tickets;

static void reap_later(pid_t pid) {
    for (int i = 0; i < 8; ++i) {
        if (g_reap[i] > 0 && waitpid(g_reap[i], NULL, WNOHANG) != 0) g_reap[i] = 0;
        if (pid > 0 && g_reap[i] == 0) { g_reap[i] = pid; pid = 0; }
    }
}

static void free_job(nf_job *j) {
    if (j->in_fd >= 0) close(j->in_fd);
    if (j->out_fd >= 0) close(j->out_fd);
    if (j->serve && j->pid > 0) { kill(j->pid, SIGTERM); reap_later(j->pid); }
    free(j->buf);
    free(j);
}

static int job_thread(void *arg) {
    nf_job *j = arg;
    char tmp[1024];
    for (;;) {
        ssize_t k = read(j->out_fd, tmp, sizeof(tmp));
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) break;
        SDL_LockMutex(g_mu);   /* NF_JOB_LINES: the main thread reads while this grows */
        int full = 0;
        if (j->len + (size_t)k + 1 > j->cap) {
            size_t nc = j->cap ? j->cap * 2 : 8192;
            while (nc < j->len + (size_t)k + 1) nc *= 2;
            char *nb = realloc(j->buf, nc);
            if (nb) { j->buf = nb; j->cap = nc; } else full = 1;
        }
        if (!full) {
            memcpy(j->buf + j->len, tmp, (size_t)k);
            j->len += (size_t)k;
            j->buf[j->len] = '\0';
        }
        SDL_UnlockMutex(g_mu);
        if (full) break;
        if (j->serve == NF_JOB_SERVE && memchr(j->buf, '\n', j->len)) break;   /* the url (or err) line */
        if (j->serve == NF_JOB_LINES && memchr(tmp, '\n', (size_t)k)) wake_ui();   /* a new line to show */
    }
    if (!j->buf && (j->buf = calloc(1, 1)) != NULL) j->cap = 1;
    int st = 0;
    if (j->serve != NF_JOB_SERVE || !memchr(j->buf ? j->buf : "", '\n', j->len)) {   /* finished (a bridge that failed too) */
        while (waitpid(j->pid, &st, 0) < 0 && errno == EINTR) {}
        j->code = exit_code(st);
        j->pid = 0;
    } else j->code = -1;
    SDL_LockMutex(g_mu);
    j->done = 1;
    int orphan = (g_cur != j);
    SDL_UnlockMutex(g_mu);
    if (orphan) { free_job(j); return 0; }
    wake_ui();
    return 0;
}

void nf_job_drop(void) {
    if (!g_mu) return;
    SDL_LockMutex(g_mu);
    nf_job *j = g_cur;
    g_cur = NULL;
    int done = j && j->done;
    /* listings only read (nothing to clean up); discovery / share lists get SIGTERM and stop at once */
    if (j && !done && j->pid > 0) kill(j->pid, j->serve == NF_JOB_LINES || j->serve == NF_JOB_INPUT ? SIGTERM : SIGKILL);
    SDL_UnlockMutex(g_mu);
    if (j && done) free_job(j);
}

unsigned nf_job_start(const char *const *args, int serve, const char *input) {
    if (!g_mu) g_mu = SDL_CreateMutex();
    nf_job_drop();
    reap_later(0);
    nf_job *j = calloc(1, sizeof(*j));
    if (!j) return 0;
    j->serve = serve;
    j->ticket = ++g_tickets ? g_tickets : ++g_tickets;
    j->pid = nf_spawn(args, &j->in_fd, &j->out_fd);
    if (j->pid < 0) {
        j->pid = 0; j->done = 1; j->code = -1;
        j->buf = strdup("err\tnobin\tpocket-netfs is not part of this build\n");
        j->len = j->buf ? strlen(j->buf) : 0;
        SDL_LockMutex(g_mu); g_cur = j; SDL_UnlockMutex(g_mu);
        return j->ticket;
    }
    if (serve != NF_JOB_SERVE) {   /* small input (a few key=value lines) fits in the pipe: no blocking */
        for (size_t off = 0, n = input ? strlen(input) : 0; off < n;) {
            ssize_t k = write(j->in_fd, input + off, n - off);
            if (k > 0) off += (size_t)k;
            else if (k < 0 && errno == EINTR) continue;
            else break;
        }
        close(j->in_fd); j->in_fd = -1;
    }
    SDL_LockMutex(g_mu);
    g_cur = j;
    SDL_UnlockMutex(g_mu);
    SDL_Thread *t = SDL_CreateThread(job_thread, "pocket-netfs", j);
    if (t) SDL_DetachThread(t);
    else { kill(j->pid, SIGKILL); waitpid(j->pid, NULL, 0); j->pid = 0; SDL_LockMutex(g_mu); j->done = 1; SDL_UnlockMutex(g_mu); }
    return j->ticket;
}

unsigned nf_job_ticket(void) {
    if (!g_mu) return 0;
    SDL_LockMutex(g_mu);
    unsigned t = g_cur ? g_cur->ticket : 0;
    SDL_UnlockMutex(g_mu);
    return t;
}

size_t nf_job_read(size_t off, char *out, size_t cap) {
    if (!g_mu || !out || cap < 2) return 0;
    SDL_LockMutex(g_mu);
    size_t n = 0;
    if (g_cur && g_cur->buf && off < g_cur->len) {
        const char *s = g_cur->buf + off;
        size_t avail = g_cur->len - off;
        if (avail > cap - 1) avail = cap - 1;
        for (size_t i = 0; i < avail; ++i) if (s[i] == '\n') n = i + 1;   /* whole lines only */
        memcpy(out, s, n);
    }
    out[n] = '\0';
    SDL_UnlockMutex(g_mu);
    return n;
}

int nf_job_busy(void) {
    if (!g_mu) return 0;
    SDL_LockMutex(g_mu);
    int b = g_cur && !g_cur->done;
    SDL_UnlockMutex(g_mu);
    return b;
}

int nf_job_result(const char **text, int *code) {
    if (!g_mu) return 0;
    SDL_LockMutex(g_mu);
    int d = g_cur && g_cur->done;
    if (d) { *text = g_cur->buf ? g_cur->buf : ""; *code = g_cur->code; }
    SDL_UnlockMutex(g_mu);
    return d;
}

void nf_bridge_stop(void) {
    if (g_bridge.in_fd >= 0) close(g_bridge.in_fd);   /* stdin EOF: the bridge exits */
    if (g_bridge.out_fd >= 0) close(g_bridge.out_fd);
    if (g_bridge.pid > 0) reap_later(g_bridge.pid);
    g_bridge.pid = 0; g_bridge.in_fd = g_bridge.out_fd = -1;
}

void nf_job_take_bridge(void) {
    if (!g_mu) return;
    SDL_LockMutex(g_mu);
    nf_job *j = g_cur;
    if (j && j->done && j->serve && j->pid > 0) {
        nf_bridge_stop();
        g_bridge.pid = j->pid; g_bridge.in_fd = j->in_fd; g_bridge.out_fd = j->out_fd;
        j->pid = 0; j->in_fd = j->out_fd = -1;
    }
    SDL_UnlockMutex(g_mu);
}

const char *nf_why(const char *c) {
    static const struct { const char *code, *why; } t[] = {
        {"auth", "Wrong user name or password"},
        {"nopass", "The saved password can't be read here: enter it again"},
        {"noshare", "That share isn't on the server"},
        {"notfound", "That folder or file isn't there"},
        {"denied", "The server doesn't allow that"},
        {"refused", "The server refused the connection"},
        {"timeout", "The server didn't answer in time"},
        {"unreachable", "Can't reach that address"},
        {"lost", "The connection dropped"},
        {"nospace", "Not enough space"},
        {"exists", "That name is already taken"},
        {"noserver", "That server isn't saved any more"},
        {"nobin", "Network places are not part of this build"},
        {"cancel", "Cancelled"},
    };
    for (size_t i = 0; c && i < sizeof(t) / sizeof(t[0]); ++i) if (!strcmp(c, t[i].code)) return t[i].why;
    return "Something went wrong talking to the server";
}
