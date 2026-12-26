/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/webd_client.h"
#include "core/dev_mode.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

/* ---- bounded JSON reader: only what STATUS needs ---- */

static const char *skip_ws(const char *p, const char *e) {
    while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
    return p;
}
static const char *skip_str(const char *p, const char *e) { /* p at opening quote */
    for (++p; p < e; ++p) {
        if (*p == '\\') { ++p; continue; }
        if (*p == '"') return p + 1;
    }
    return NULL;
}
static const char *skip_val(const char *p, const char *e, int depth) {
    p = skip_ws(p, e);
    if (!p || p >= e || depth > 6) return NULL;
    if (*p == '"') return skip_str(p, e);
    if (*p == '{' || *p == '[') {
        char close = (*p == '{') ? '}' : ']';
        p = skip_ws(p + 1, e);
        if (p < e && *p == close) return p + 1;
        while (p && p < e) {
            if (close == '}') {
                p = skip_ws(p, e);
                if (p >= e || *p != '"') return NULL;
                p = skip_str(p, e);
                if (!p) return NULL;
                p = skip_ws(p, e);
                if (p >= e || *p != ':') return NULL;
                ++p;
            }
            p = skip_val(p, e, depth + 1);
            if (!p) return NULL;
            p = skip_ws(p, e);
            if (p >= e) return NULL;
            if (*p == ',') { ++p; continue; }
            return *p == close ? p + 1 : NULL;
        }
        return NULL;
    }
    while (p < e && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n') ++p;
    return p;
}
/* Value of `key` in the object starting at p (NULL if absent). */
static const char *obj_get(const char *p, const char *e, const char *key) {
    size_t kl = strlen(key);
    p = skip_ws(p, e);
    if (!p || p >= e || *p != '{') return NULL;
    p = skip_ws(p + 1, e);
    while (p && p < e && *p == '"') {
        const char *ks = p + 1, *ke = skip_str(p, e);
        if (!ke) return NULL;
        p = skip_ws(ke, e);
        if (p >= e || *p != ':') return NULL;
        p = skip_ws(p + 1, e);
        if ((size_t)(ke - 1 - ks) == kl && memcmp(ks, key, kl) == 0) return p;
        p = skip_val(p, e, 0);
        if (!p) return NULL;
        p = skip_ws(p, e);
        if (p < e && *p == ',') p = skip_ws(p + 1, e);
    }
    return NULL;
}
static void get_str(const char *o, const char *e, const char *key, char *dst, size_t cap) {
    const char *p = obj_get(o, e, key);
    size_t n = 0;
    dst[0] = '\0';
    if (!p || p >= e || *p != '"') return;
    for (++p; p < e && *p != '"' && n + 1 < cap; ++p) {
        if (*p == '\\' && p + 1 < e) {
            ++p;
            if (*p == 'u') { dst[n++] = '?'; p += 4 < (e - p) ? 4 : 0; continue; }
            dst[n++] = (*p == 'n' || *p == 't') ? ' ' : *p;
        } else if ((unsigned char)*p >= 0x20) dst[n++] = *p;
    }
    dst[n] = '\0';
}
static long long get_num(const char *o, const char *e, const char *key, long long dflt) {
    const char *p = obj_get(o, e, key);
    if (!p || p >= e) return dflt;
    if (*p == 't') return 1;
    if (*p == 'f') return 0;
    char buf[24]; size_t n = 0;
    while (p < e && n + 1 < sizeof buf && ((*p >= '0' && *p <= '9') || *p == '-')) buf[n++] = *p++;
    buf[n] = '\0';
    return n ? strtoll(buf, NULL, 10) : dflt;
}

int webd_parse_status(const char *json, webd_status_t *s) {
    const char *e = json + strlen(json), *o = skip_ws(json, e);
    if (!o || o >= e || *o != '{' || !skip_val(o, e, 0)) return -1;
    memset(s, 0, sizeof *s);
    s->reachable = 1;
    s->enabled = get_num(o, e, "enabled", 0) != 0;
    get_str(o, e, "state", s->state, sizeof s->state);
    get_str(o, e, "error", s->error, sizeof s->error);
    get_str(o, e, "url", s->url, sizeof s->url);
    get_str(o, e, "ip", s->ip, sizeof s->ip);
    get_str(o, e, "pin", s->pin, sizeof s->pin);
    get_str(o, e, "qr_url", s->qr_url, sizeof s->qr_url);
    s->port = (int)get_num(o, e, "port", 0);
    s->qr_expires_in = (int)get_num(o, e, "qr_expires_in", 0);
    s->paired_sessions = (int)get_num(o, e, "paired_sessions", 0);
    s->pair_seq = (int)get_num(o, e, "pair_seq", 0);
    s->uploads_active = (int)get_num(o, e, "uploads_active", 0);
    s->busy = get_num(o, e, "busy", 0) != 0;
    s->active_requests = (int)get_num(o, e, "active_requests", 0);
    int n = (int)get_num(o, e, "qr_size", 0);
    const char *q = obj_get(o, e, "qr");
    if (n > 0 && n <= WEBD_QR_MAX && q && *q == '[') {
        const char *p = skip_ws(q + 1, e); int rows = 0;
        while (rows < n && p < e && *p == '"') {
            const char *re = skip_str(p, e);
            if (!re || (int)(re - 1 - (p + 1)) != n) break;
            memcpy(s->qr[rows], p + 1, (size_t)n);
            s->qr[rows][n] = '\0';
            ++rows;
            p = skip_ws(re, e);
            if (p < e && *p == ',') p = skip_ws(p + 1, e);
        }
        if (rows == n) s->qr_size = n;
    }
    const char *a = obj_get(o, e, "sessions");
    if (a && *a == '[') {
        const char *p = skip_ws(a + 1, e);
        while (p < e && *p == '{' && s->nsessions < WEBD_MAX_SESSIONS) {
            webd_session_t *w = &s->sessions[s->nsessions++];
            get_str(p, e, "id", w->id, sizeof w->id);
            get_str(p, e, "label", w->label, sizeof w->label);
            get_str(p, e, "ip", w->ip, sizeof w->ip);
            w->last_seen = get_num(p, e, "last_seen", 0);
            p = skip_val(p, e, 0);
            if (!p) break;
            p = skip_ws(p, e);
            if (p < e && *p == ',') p = skip_ws(p + 1, e);
        }
    }
    a = obj_get(o, e, "uploads");
    if (a && *a == '[') {
        const char *p = skip_ws(a + 1, e);
        while (p < e && *p == '{' && s->nuploads < WEBD_MAX_UPLOADS) {
            webd_upload_t *u = &s->uploads[s->nuploads++];
            get_str(p, e, "name", u->name, sizeof u->name);
            get_str(p, e, "root", u->root, sizeof u->root);
            u->bytes = get_num(p, e, "bytes", 0);
            u->total = get_num(p, e, "total", 0);
            p = skip_val(p, e, 0);
            if (!p) break;
            p = skip_ws(p, e);
            if (p < e && *p == ',') p = skip_ws(p + 1, e);
        }
    }
    return s->state[0] ? 0 : -1;
}

/* ---- socket ---- */

static int sock_cmd_t(const char *cmd, char *resp, size_t cap, int timeout_ms) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    const char *p = getenv("POCKET_WEBD_SOCK");
    snprintf(a.sun_path, sizeof a.sun_path, "%s", (p && *p) ? p : "/tmp/pocket-webd.sock");
    struct timeval tv = {timeout_ms / 1000, (timeout_ms % 1000) * 1000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) < 0) { close(fd); return -1; }
    char line[300];
    int n = snprintf(line, sizeof line, "%s\n", cmd);
    if (n <= 0 || write(fd, line, (size_t)n) != n) { close(fd); return -1; }
    size_t off = 0;
    while (off + 1 < cap) {
        ssize_t r = read(fd, resp + off, cap - 1 - off);
        if (r <= 0) break;
        off += (size_t)r;
        if (resp[off - 1] == '\n') break;
    }
    resp[off] = '\0';
    close(fd);
    return off ? 0 : -1;
}

static int sock_cmd(const char *cmd, char *resp, size_t cap) { return sock_cmd_t(cmd, resp, cap, 1000); }

/* ---- worker + cache ---- */

#define CMDQ 4
static SDL_mutex *g_mu;
static SDL_cond *g_cv;
static SDL_Thread *g_thread;
static webd_status_t g_st;
static int g_have_baseline, g_last_seq, g_new_pairs;
static Uint32 g_interest;           /* tick of the last webd_interest(); 0 = never */
static char g_q[CMDQ][64];
static int g_qn;

static int fake_active(void) {
    const char *f = getenv("POCKETOS_FAKE_WEBD_STATUS");
    return f && f[0];
}

static void publish(const webd_status_t *n) {
    SDL_LockMutex(g_mu);
    if (g_have_baseline && n->pair_seq > g_last_seq) g_new_pairs += n->pair_seq - g_last_seq;
    if (n->reachable) { g_have_baseline = 1; g_last_seq = n->pair_seq; }
    unsigned gen = g_st.qr_gen;
    if (strcmp(n->qr_url, g_st.qr_url) != 0 || n->qr_size != g_st.qr_size) ++gen;
    g_st = *n;
    g_st.qr_gen = gen;
    SDL_UnlockMutex(g_mu);
}

static void poll_status(void) {
    static char buf[16384];
    static webd_status_t n;
    if (fake_active()) {
        FILE *f = fopen(getenv("POCKETOS_FAKE_WEBD_STATUS"), "r");
        size_t k = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
        if (f) fclose(f);
        buf[k] = '\0';
    } else if (sock_cmd("STATUS", buf, sizeof buf) != 0) buf[0] = '\0';
    if (!buf[0] || webd_parse_status(buf, &n) != 0) { memset(&n, 0, sizeof n); strcpy(n.state, "off"); }
    publish(&n);
}

/* Sleeps on g_cv until a command, a new webd_interest() or the next due poll:
 * no wakeups at all while the companion is off and no companion UI is open. */
static int worker(void *arg) {
    (void)arg;
    Uint32 last = 0;
    int first = 1;
    SDL_LockMutex(g_mu);
    for (;;) {
        char cmd[64] = "";
        if (g_qn > 0) { memcpy(cmd, g_q[0], sizeof cmd); memmove(g_q[0], g_q[1], sizeof g_q[0] * (CMDQ - 1)); --g_qn; }
        Uint32 vis = g_interest, now = SDL_GetTicks();
        int on = g_st.reachable && g_st.enabled;
        if (cmd[0]) {
            SDL_UnlockMutex(g_mu);
            char resp[128];
            if (!fake_active()) sock_cmd(cmd, resp, sizeof resp);
            poll_status(); last = SDL_GetTicks();
            SDL_LockMutex(g_mu);
            continue;
        }
        int visible = vis && now - vis < 2000u;
        Uint32 every = visible ? 1000u : 3000u;
        if (first || ((visible || on) && now - last >= every)) {
            first = 0;
            SDL_UnlockMutex(g_mu);
            poll_status(); last = SDL_GetTicks();
            SDL_LockMutex(g_mu);
            continue;
        }
        if (!visible && !on) { SDL_CondWait(g_cv, g_mu); continue; }   /* until a command or interest */
        Uint32 due = every - (now - last);
        if (visible && 2000u - (now - vis) < due) due = 2000u - (now - vis);   /* interest lapses: 3 s or idle */
        SDL_CondWaitTimeout(g_cv, g_mu, due ? due : 1);
    }
    SDL_UnlockMutex(g_mu);
    return 0;
}

void webd_frame(void) {
    if (g_thread) return;
    g_mu = SDL_CreateMutex();
    g_cv = SDL_CreateCond();
    if (!g_mu || !g_cv) return;
    memset(&g_st, 0, sizeof g_st);
    strcpy(g_st.state, "off");
    g_thread = SDL_CreateThread(worker, "webd", NULL);
    if (g_thread) SDL_DetachThread(g_thread);
}

void webd_interest(void) {
    webd_frame();
    if (!g_mu) return;
    SDL_LockMutex(g_mu);
    Uint32 now = SDL_GetTicks();
    int lapsed = !g_interest || now - g_interest >= 2000u;
    g_interest = now ? now : 1u;   /* 0 means "none"; now|1 could sit 1 ms in the future and read as lapsed-never */
    if (lapsed) SDL_CondSignal(g_cv);   /* the worker may be idle: poll at 1 s from now on */
    SDL_UnlockMutex(g_mu);
}

void webd_get(webd_status_t *out) {
    webd_frame();
    if (!g_mu) { memset(out, 0, sizeof *out); strcpy(out->state, "off"); return; }
    SDL_LockMutex(g_mu);
    *out = g_st;
    SDL_UnlockMutex(g_mu);
}

int webd_command(const char *cmd) {
    webd_frame();
    if (!g_mu || !cmd || !cmd[0] || strlen(cmd) >= sizeof g_q[0]) return -1;
    if (dev_snapshot_active() && !fake_active()) return -1;
    int rc = -1;
    SDL_LockMutex(g_mu);
    if (g_qn < CMDQ) { snprintf(g_q[g_qn++], sizeof g_q[0], "%s", cmd); rc = 0; SDL_CondSignal(g_cv); }
    SDL_UnlockMutex(g_mu);
    return rc;
}

int webd_take_new_pairs(void) {
    if (!g_mu) return 0;
    SDL_LockMutex(g_mu);
    int n = g_new_pairs;
    g_new_pairs = 0;
    SDL_UnlockMutex(g_mu);
    return n;
}

int webd_command_sync(const char *cmd, int timeout_ms) {
    if (!cmd || !cmd[0] || strlen(cmd) >= 200 || fake_active() || dev_snapshot_active()) return -1;
    char resp[64];
    if (sock_cmd_t(cmd, resp, sizeof resp, timeout_ms > 0 ? timeout_ms : 1000) != 0) return -1;
    return strncmp(resp, "OK", 2) == 0 ? 0 : -1;
}

int webd_busy(void) {
    if (!g_mu) return 0;
    SDL_LockMutex(g_mu);
    int b = g_st.reachable && g_st.busy;
    SDL_UnlockMutex(g_mu);
    return b;
}
