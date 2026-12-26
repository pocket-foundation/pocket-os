/* SPDX-License-Identifier: AGPL-3.0-only */
/* Network settings backend: every pocket-net call runs on a worker thread
 * (docs/ux/network-settings.md §1). Workers return raw stdout; parsing and all
 * state live on the UI thread (settings_net_tick, called by the shell each frame). */
#define _POSIX_C_SOURCE 200809L
#ifdef __linux__
#define _GNU_SOURCE   /* pipe2 */
#endif
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_net_priv.h"
#include "core/dev_mode.h"
#include "core/fsx.h"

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

#define NET_BIN "/usr/libexec/pocketos/pocket-net"
#define OUT_CAP 16384

typedef struct job_s {
    net_job_t tag;
    char *argv[8];
    char *in, *arg, *out;
    int rc;
    Uint32 ready_at;
    struct job_s *next;
} job_t;

net_panel_t g_net_panel = NP_CLOSED;
static SDL_mutex *g_mu;
static job_t *g_done;
static volatile int g_busy[J_COUNT];

static wifi_status_t g_ws;
static wifi_scan_t   g_scan[NET_SCAN_MAX];
static wifi_saved_t  g_saved[NET_SAVED_MAX];
static int g_nscan, g_nsaved, g_scan_seen;
static bt_status_t g_bs;
static bt_dev_t g_paired[NET_BT_MAX], g_nearby[NET_BT_MAX];
static int g_npaired, g_nnearby;
static Uint32 g_settings_seen;

/* Snapshot mode never runs pocket-net; the dev fake stands in when asked. */
static const char *net_bin(void) {
    static int probed;
    static const char *bin;
    if (!probed) { bin = (!dev_snapshot_active() && access(NET_BIN, X_OK) == 0) ? NET_BIN : NULL; probed = 1; }
    return bin;
}

int net_backend(void) { return net_fake_on() || net_bin() != NULL; }
int net_busy(net_job_t j) { return g_busy[j]; }

/* Close-on-exec from the start: worker threads spawn concurrently, and a pipe
 * without it leaks into every other child, including the daemons they start
 * (wpa_supplicant, udhcpc), which then hold its write end forever: the reader
 * never sees EOF and the job stays busy ("connecting" / "turning off"). */
static void wipe(char *p) { if (p) { volatile char *v = p; while (*v) *v++ = 0; } }

/* posix_spawn with stdin / stdout pipes: no shell, no quoting, nothing on argv
 * that should stay private (the password goes through stdin). */
static char *run_capture(char *const argv[], const char *in, int *rc) {
    int op[2], ip[2] = {-1, -1};
    *rc = -1;
    if (fsx_pipe(op) != 0) return NULL;
    if (in && fsx_pipe(ip) != 0) { close(op[0]); close(op[1]); return NULL; }
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    if (in) { posix_spawn_file_actions_adddup2(&fa, ip[0], 0); posix_spawn_file_actions_addclose(&fa, ip[1]); }
    else posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, op[1], 1);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addclose(&fa, op[0]);
    pid_t pid;
    int e = posix_spawn(&pid, argv[0], &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    close(op[1]);
    if (in) close(ip[0]);
    if (e != 0) { close(op[0]); if (in) close(ip[1]); return NULL; }
    if (in) {   /* SIGPIPE is blocked on this thread: a dead child gives EPIPE */
        size_t n = strlen(in), off = 0;
        while (off < n) {
            ssize_t w = write(ip[1], in + off, n - off);
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) break;
            off += (size_t)w;
        }
        if (off == n) { ssize_t w = write(ip[1], "\n", 1); (void)w; }
        close(ip[1]);
    }
    char *buf = malloc(OUT_CAP);
    size_t len = 0;
    if (buf) {
        ssize_t got;
        while ((got = read(op[0], buf + len, OUT_CAP - 1 - len)) != 0) {
            if (got < 0) { if (errno == EINTR) continue; break; }
            len += (size_t)got;
            if (len >= OUT_CAP - 1) break;
        }
        buf[len] = '\0';
    }
    close(op[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    *rc = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    return buf;
}

static void job_free(job_t *jb) {
    for (int i = 0; jb->argv[i]; ++i) free(jb->argv[i]);
    if (jb->in) { wipe(jb->in); free(jb->in); }
    free(jb->arg);
    free(jb->out);
    free(jb);
}

static void job_done(job_t *jb) {
    SDL_LockMutex(g_mu);
    job_t **pp = &g_done;
    while (*pp) pp = &(*pp)->next;
    *pp = jb;
    SDL_UnlockMutex(g_mu);
}

static int job_thread(void *p) {
    job_t *jb = p;
    sigset_t s;
    sigemptyset(&s);
    sigaddset(&s, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &s, NULL);
    jb->out = run_capture(jb->argv, jb->in, &jb->rc);
    if (jb->in) wipe(jb->in);
#ifdef __linux__
    struct timespec zero = {0, 0};
    while (sigtimedwait(&s, NULL, &zero) > 0) {}   /* drop a pending SIGPIPE */
#else
    sigset_t pend;   /* no sigtimedwait on macOS: consume only what is pending */
    for (int sig; sigpending(&pend) == 0 && sigismember(&pend, SIGPIPE);) sigwait(&s, &sig);
#endif
    job_done(jb);
    return 0;
}

int net_spawn(net_job_t j, const char *const *argv, const char *stdin_data, const char *arg) {
    if (g_busy[j] || !net_backend()) return 0;
    if (!g_mu) g_mu = SDL_CreateMutex();
    job_t *jb = calloc(1, sizeof(*jb));
    if (!jb) return 0;
    jb->tag = j;
    jb->arg = strdup(arg ? arg : "");
    if (stdin_data) jb->in = strdup(stdin_data);
    g_busy[j] = 1;
    if (net_fake_on()) {
        Uint32 delay = 0;
        jb->out = net_fake_exec(argv, stdin_data, &jb->rc, &delay);
        jb->ready_at = SDL_GetTicks() + delay;
        job_done(jb);
        return 1;
    }
    jb->argv[0] = strdup(net_bin());
    for (int i = 0; argv[i] && i < 6; ++i) jb->argv[i + 1] = strdup(argv[i]);
    SDL_Thread *t = SDL_CreateThread(job_thread, "pocket-net", jb);
    if (!t) { g_busy[j] = 0; job_free(jb); return 0; }
    SDL_DetachThread(t);
    return 1;
}

const char *net_result_text(const char *out) {
    static char res[32];
    const char *p = out ? strstr(out, "result=") : NULL;
    res[0] = '\0';
    if (p) { p += 7; size_t n = strcspn(p, "\r\n"); snprintf(res, sizeof(res), "%.*s", (int)(n < 31 ? n : 31), p); }
    return res;
}

/* iw / wpa_cli print names with \xNN, \\ and \" escapes: back to raw bytes. */
static void unescape(char *s) {
    char *o = s;
    for (const char *p = s; *p; ++p) {
        if (p[0] == '\\' && p[1] == 'x' && p[2] && p[3]) {
            char h[3] = {p[2], p[3], 0};
            char *end;
            long v = strtol(h, &end, 16);
            if (*end == '\0' && v > 0) { *o++ = (char)v; p += 3; continue; }
        }
        if (p[0] == '\\' && (p[1] == '\\' || p[1] == '"')) { *o++ = p[1]; ++p; continue; }
        *o++ = *p;
    }
    *o = '\0';
}

/* Iterates the lines of out (modified in place). */
#define FOR_LINES(out, line) \
    for (char *sv_ = NULL, *line = strtok_r((out), "\n", &sv_); line; line = strtok_r(NULL, "\n", &sv_))

static void parse_status(char *out) {
    wifi_status_t s;
    memset(&s, 0, sizeof(s));
    s.known = 1;
    s.hw = 1;
    s.since = -1;
    FOR_LINES(out, l) {
        if (!strncmp(l, "hw=", 3)) s.hw = atoi(l + 3);
        else if (!strncmp(l, "enabled=", 8)) s.enabled = atoi(l + 8);
        else if (!strncmp(l, "signal=", 7)) s.dbm = atoi(l + 7);
        else if (!strncmp(l, "saved=", 6)) s.saved = atoi(l + 6);
        else if (!strncmp(l, "autojoin=", 9)) s.autojoin = atoi(l + 9);
        else if (!strncmp(l, "ip=", 3)) snprintf(s.ip, sizeof(s.ip), "%s", l + 3);
        else if (!strncmp(l, "reason=", 7)) snprintf(s.reason, sizeof(s.reason), "%s", l + 7);
        else if (!strncmp(l, "ssid=", 5)) snprintf(s.ssid, sizeof(s.ssid), "%s", l + 5);
        else if (!strncmp(l, "since=", 6)) s.since = l[6] ? atoi(l + 6) : -1;
        else if (!strncmp(l, "inet=", 5)) snprintf(s.inet, sizeof(s.inet), "%s", l + 5);
        else if (!strncmp(l, "drop=", 5)) {   /* epoch|802.11 reason|words */
            const char *w = strrchr(l + 5, '|');
            s.drop_at = atol(l + 5);
            snprintf(s.drop, sizeof(s.drop), "%s", w ? w + 1 : "");
        } else if (!strncmp(l, "state=", 6)) {
            const char *v = l + 6;
            s.state = !strcmp(v, "idle") ? WS_IDLE : !strcmp(v, "connecting") ? WS_CONNECTING
                    : !strcmp(v, "connected") ? WS_CONNECTED : !strcmp(v, "failed") ? WS_FAILED
                    : !strcmp(v, "reconnecting") ? WS_RECONNECTING : WS_OFF;
        }
    }
    g_ws = s;
}

int net_no_internet(const wifi_status_t *w) {
    return w->state == WS_CONNECTED && w->inet[0] && strcmp(w->inet, "ok") != 0;
}

static void parse_scan(char *out) {
    g_nscan = 0;
    FOR_LINES(out, l) {
        if (g_nscan >= NET_SCAN_MAX) break;
        char *b = strrchr(l, '|');               /* name|dBm|sec: split at the last two bars */
        if (!b || b == l) continue;
        *b = '\0';
        char *a = strrchr(l, '|');
        if (!a || a == l) continue;
        *a = '\0';
        wifi_scan_t *it = &g_scan[g_nscan];
        snprintf(it->sec, sizeof(it->sec), "%s", b + 1);
        it->dbm = atoi(a + 1);
        snprintf(it->ssid, sizeof(it->ssid), "%s", l);
        unescape(it->ssid);
        if (it->ssid[0]) g_nscan++;
    }
    g_scan_seen = 1;
}

static void parse_saved(char *out) {
    g_nsaved = 0;
    FOR_LINES(out, l) {
        if (g_nsaved >= NET_SAVED_MAX) break;
        int aj = 0, hid = 0, n = 0;
        char sec[8] = "";
        if (sscanf(l, "%d|%d|%7[^|]|%n", &aj, &hid, sec, &n) < 3 || n <= 0 || !l[n]) continue;
        wifi_saved_t *it = &g_saved[g_nsaved++];
        it->autojoin = aj; it->hidden = hid; it->open = !strcmp(sec, "OPEN");
        snprintf(it->ssid, sizeof(it->ssid), "%s", l + n);
    }
}

static void parse_bt_status(char *out) {
    bt_status_t s;
    memset(&s, 0, sizeof(s));
    s.known = 1;
    FOR_LINES(out, l) {
        if (!strncmp(l, "enabled=", 8)) s.enabled = atoi(l + 8);
        else if (!strncmp(l, "connected=", 10)) s.connected = atoi(l + 10);
        else if (!strncmp(l, "device=", 7)) snprintf(s.device, sizeof(s.device), "%s", l + 7);
    }
    g_bs = s;
}

/* paired: mac|connected[:icon]|name; nearby: mac|name. */
static int parse_bt_list(char *out, bt_dev_t *list, int paired) {
    int n = 0;
    FOR_LINES(out, l) {
        if (n >= NET_BT_MAX) break;
        char *a = strchr(l, '|');
        if (!a) continue;
        *a = '\0';
        bt_dev_t *d = &list[n];
        memset(d, 0, sizeof(*d));
        snprintf(d->mac, sizeof(d->mac), "%s", l);
        const char *name = a + 1;
        if (paired) {
            char *b = strchr(a + 1, '|');
            if (!b) continue;
            d->connected = atoi(a + 1);
            const char *ic = memchr(a + 1, ':', (size_t)(b - (a + 1)));
            if (ic) snprintf(d->icon, sizeof(d->icon), "%.*s", (int)(b - ic - 1), ic + 1);
            name = b + 1;
        }
        snprintf(d->name, sizeof(d->name), "%s", name[0] ? name : d->mac);
        n++;
    }
    return n;
}

static void dispatch(app_ctx_t *ctx, job_t *jb) {
    g_busy[jb->tag] = 0;
    char *out = jb->out ? jb->out : (char[1]){0};
    char res[32];
    snprintf(res, sizeof(res), "%s", net_result_text(out));
    switch (jb->tag) {
    case J_STATUS: if (jb->rc == 0) parse_status(out); break;
    case J_SCAN:   if (jb->rc == 0) parse_scan(out); break;
    case J_SAVED:  if (jb->rc == 0) parse_saved(out); break;
    case J_BT_STATUS: if (jb->rc == 0) parse_bt_status(out); break;
    case J_BT_PAIRED: if (jb->rc == 0) g_npaired = parse_bt_list(out, g_paired, 1); break;
    case J_BT_SCAN:   if (jb->rc == 0) g_nnearby = parse_bt_list(out, g_nearby, 0); break;
    default: break;
    }
    if (jb->tag >= J_BT_STATUS) bt_on_result(ctx, jb->tag, jb->rc, res, jb->arg);
    else wifi_on_result(ctx, jb->tag, jb->rc, res, jb->arg);
}

const wifi_status_t *net_wifi(void) { return &g_ws; }
int net_scan_list(const wifi_scan_t **out) { *out = g_scan; return g_nscan; }
int net_saved_list(const wifi_saved_t **out) { *out = g_saved; return g_nsaved; }
int net_scan_seen(void) { return g_scan_seen; }
void net_scan_reset(void) { g_scan_seen = 0; }
const bt_status_t *net_bt(void) { return &g_bs; }
int net_bt_paired(const bt_dev_t **out) { *out = g_paired; return g_npaired; }
int net_bt_nearby(const bt_dev_t **out) { *out = g_nearby; return g_nnearby; }
void net_mark_settings_visible(void) { g_settings_seen = SDL_GetTicks(); }

/* Hands finished jobs to the UI thread (fake jobs wait for their delay). */
void net_pop_jobs(app_ctx_t *ctx) {
    if (!g_mu) return;
    Uint32 now = SDL_GetTicks();
    for (;;) {
        job_t *jb = NULL;
        SDL_LockMutex(g_mu);
        for (job_t **pp = &g_done; *pp; pp = &(*pp)->next)
            if ((Sint32)(now - (*pp)->ready_at) >= 0) { jb = *pp; *pp = jb->next; break; }
        SDL_UnlockMutex(g_mu);
        if (!jb) return;
        dispatch(ctx, jb);
        job_free(jb);
    }
}
Uint32 net_settings_seen(void) { return g_settings_seen; }
