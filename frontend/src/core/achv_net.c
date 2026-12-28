/* SPDX-License-Identifier: AGPL-3.0-only */
/* Requests to retroachievements.org and the list of what it does not know of yet (achv_net.h). */
#define _POSIX_C_SOURCE 200809L
#include "core/achv_net.h"
#include "core/achv_account.h"
#include "core/clock.h"
#include "core/fsx.h"
#include "rc_api_runtime.h"

#include <SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX_BODY (8u << 20)

static char g_agent[160] = "PocketOS (Linux)";
static SDL_SpinLock g_lk_agent;

const char *achv_host(void) { const char *h = getenv("POCKET_RA_HOST"); return h && h[0] ? h : NULL; }

/* Names of cores go into a header: letters that have a meaning there become "_". */
static void clean(char *out, size_t cap, const char *in) {
    size_t n = 0;
    for (; *in && n + 1 < cap; ++in) out[n++] = (*in > ' ' && *in < 127 && !strchr("()<>@,;:\\\"/[]?={}", *in)) ? *in : '_';
    out[n] = '\0';
}

void achv_agent(const char *core, const char *version) {
    char ver[32] = "", c[48], v[48], a[160];
    FILE *f = fopen("/etc/pocketos/version", "re");
    if (f) { if (fgets(ver, sizeof(ver), f)) ver[strcspn(ver, "\r\n")] = '\0'; fclose(f); }
    clean(c, sizeof(c), core ? core : ""); clean(v, sizeof(v), version ? version : "0");
    if (core) snprintf(a, sizeof(a), "PocketOS/%s (Linux) %s/%s", ver[0] ? ver : "0", c, v);
    else snprintf(a, sizeof(a), "PocketOS/%s (Linux)", ver[0] ? ver : "0");
    SDL_AtomicLock(&g_lk_agent);
    memcpy(g_agent, a, sizeof(a));
    SDL_AtomicUnlock(&g_lk_agent);
}

/* ---- curl ---- */

static void quoted(FILE *f, const char *key, const char *val) {   /* one line of a curl config */
    fprintf(f, "%s = \"", key);
    for (; *val; ++val) {
        if (*val == '"' || *val == '\\') fputc('\\', f);
        if (*val != '\n' && *val != '\r') fputc(*val, f);
    }
    fputs("\"\n", f);
}

typedef struct { pid_t pid; FILE *in; int out; } curl_t;

static int curl_start(curl_t *c, int gentle) {
    char *const quick[] = {"curl", "-q", "-K", "-", NULL}, *const slow[] = {"nice", "-n", "15", "curl", "-q", "-K", "-", NULL};
    int in[2], out[2];
    if (fsx_pipe(in) != 0) return -1;
    if (fsx_pipe(out) != 0) { close(in[0]); close(in[1]); return -1; }
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, in[0], 0);
    posix_spawn_file_actions_adddup2(&fa, out[1], 1);
    int rc = fsx_spawn(&c->pid, gentle ? "nice" : "curl", &fa, gentle ? slow : quick);
    posix_spawn_file_actions_destroy(&fa);
    close(in[0]); close(out[1]);
    c->out = out[0];
    c->in = rc == 0 ? fdopen(in[1], "w") : NULL;
    char a[160];
    SDL_AtomicLock(&g_lk_agent);
    memcpy(a, g_agent, sizeof(a));
    SDL_AtomicUnlock(&g_lk_agent);
    if (c->in) { quoted(c->in, "user-agent", a); fputs("silent\nconnect-timeout = 10\n", c->in); return 0; }
    close(in[1]); close(out[0]);
    if (rc == 0) while (waitpid(c->pid, NULL, 0) < 0 && errno == EINTR) {}
    return -1;
}

static char *curl_end(curl_t *c, size_t *len) {   /* everything it says */
    char *b = NULL;
    size_t n = 0, cap = 0;
    fclose(c->in);
    for (;;) {
        if (cap - n < 4096) {
            char *w = cap < MAX_BODY ? realloc(b, cap = cap ? cap * 2 : 16384) : NULL;
            if (!w) break;
            b = w;
        }
        ssize_t r = read(c->out, b + n, cap - n - 1);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        n += (size_t)r;
    }
    close(c->out);
    while (waitpid(c->pid, NULL, 0) < 0 && errno == EINTR) {}
    if (b) b[n] = '\0';
    *len = b ? n : 0;
    return b;
}

int achv_http(const char *url, const char *post, char **body, size_t *len) {
    curl_t c;
    *body = NULL; *len = 0;
    if (curl_start(&c, 0) != 0) return 0;
    fputs("max-time = 30\nwrite-out = \"\\n%{http_code}\"\n", c.in);
    quoted(c.in, "url", url);
    if (post) quoted(c.in, "data", post);
    char *b = curl_end(&c, len), *nl = b ? strrchr(b, '\n') : NULL;
    if (!nl) { free(b); *len = 0; return 0; }
    int status = atoi(nl + 1);
    *nl = '\0';
    *len = (size_t)(nl - b);
    *body = b;
    return status;
}

void achv_fetch(char *const *pairs, int n) {
    curl_t c;
    size_t len;
    char part[720];
    if (n <= 0 || curl_start(&c, 1) != 0) return;
    fputs("fail\nspeed-limit = 200\nspeed-time = 20\n", c.in);
    for (int i = 0; i < n; ++i) {
        snprintf(part, sizeof(part), "%s.part", pairs[i * 2 + 1]);
        quoted(c.in, "url", pairs[i * 2]);
        quoted(c.in, "output", part);
    }
    /* A name for each that arrived whole: curl says so, one line per file. */
    fputs("write-out = \"%{http_code} %{exitcode} %{urlnum}\\n\"\n", c.in);
    char *b = curl_end(&c, &len);
    for (char *p = b; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        int code = 0, ex = 1, i = -1;
        if (sscanf(p, "%d %d %d", &code, &ex, &i) != 3 || code != 200 || ex != 0 || i < 0 || i >= n) continue;
        snprintf(part, sizeof(part), "%s.part", pairs[i * 2 + 1]);
        rename(part, pairs[i * 2 + 1]);
    }
    free(b);
    for (int i = 0; i < n; ++i) { snprintf(part, sizeof(part), "%s.part", pairs[i * 2 + 1]); unlink(part); }
}

/* ---- not confirmed yet ---- */

#define MAX_UNSENT 512
typedef struct { unsigned id; long long at; char hash[36], user[64]; } unsent_t;
static unsent_t     g_u[MAX_UNSENT];
static int          g_n = -1;           /* -1: the card was not read yet */
static SDL_SpinLock g_lk_once;
static SDL_mutex   *g_mx;

static void lock(void) {
    SDL_AtomicLock(&g_lk_once);
    if (!g_mx) g_mx = SDL_CreateMutex();
    SDL_AtomicUnlock(&g_lk_once);
    SDL_LockMutex(g_mx);
}
static void unlock(void) { SDL_UnlockMutex(g_mx); }

static void path_of(char *out, size_t cap) { snprintf(out, cap, "%s/unsent.tsv", achv_dir()); }

static void load(void) {
    char p[640], line[256];
    if (g_n >= 0) return;
    g_n = 0;
    path_of(p, sizeof(p));
    FILE *f = fopen(p, "re");
    while (f && g_n < MAX_UNSENT && fgets(line, sizeof(line), f)) {
        unsent_t *u = &g_u[g_n];
        if (sscanf(line, "%u\t%lld\t%35[0-9a-f]\t%63[^\t\r\n]", &u->id, &u->at, u->hash, u->user) == 4) ++g_n;
    }
    if (f) fclose(f);
}

static void save(void) {
    char p[640];
    fsx_out_t o;
    path_of(p, sizeof(p));
    if (g_n == 0) { unlink(p); return; }
    FILE *f = fsx_begin(&o, p);
    if (!f) return;
    for (int i = 0; i < g_n; ++i) fprintf(f, "%u\t%lld\t%s\t%s\n", g_u[i].id, g_u[i].at, g_u[i].hash, g_u[i].user);
    fsx_commit(&o, 1);
}

static int find(const char *user, unsigned id) {
    for (int i = 0; i < g_n; ++i) if (g_u[i].id == id && !strcmp(g_u[i].user, user)) return i;
    return -1;
}

void achv_unsent_add(const char *user, unsigned id, const char *hash) {
    lock(); load();
    if (g_n < MAX_UNSENT && find(user, id) < 0) {
        unsent_t *u = &g_u[g_n++];
        u->id = id; u->at = clock_valid() ? (long long)time(NULL) : 0;
        snprintf(u->hash, sizeof(u->hash), "%s", hash && hash[0] ? hash : "0");
        snprintf(u->user, sizeof(u->user), "%s", user);
        save();
    }
    unlock();
}

void achv_unsent_done(const char *user, unsigned id) {
    lock(); load();
    int i = find(user, id);
    if (i >= 0) { g_u[i] = g_u[--g_n]; save(); }
    unlock();
}

int achv_unsent_of(const char *user, const char *hash, unsigned *id, long long *at, int max) {
    int n = 0;
    lock(); load();
    for (int i = 0; i < g_n && n < max; ++i)
        if (!strcmp(g_u[i].user, user) && !strcmp(g_u[i].hash, hash)) { id[n] = g_u[i].id; at[n++] = g_u[i].at; }
    unlock();
    return n;
}

static int next(const char *user, int skip, unsent_t *out) {
    int hit = 0;
    lock(); load();
    for (int i = 0; i < g_n && !hit; ++i) if (!strcmp(g_u[i].user, user) && skip-- == 0) { *out = g_u[i]; hit = 1; }
    unlock();
    return hit;
}

int achv_unsent_count(void) {
    achv_acc_t a = achv_acc();
    unsent_t u;
    int n = 0;
    while (a.user[0] && next(a.user, n, &u)) ++n;
    return n;
}

int achv_award_answer(int status, const char *body, size_t len) {
    if (status <= 0 || status == 429 || status >= 500) return -1;
    rc_api_award_achievement_response_t r;
    rc_api_server_response_t s = {body ? body : "", len, status};
    int rc = rc_api_process_award_achievement_server_response(&r, &s), ok = rc == RC_OK && r.response.succeeded;
    rc_api_destroy_award_achievement_response(&r);
    if (ok) return 1;
    /* A login page of a Wi-Fi network is no answer of theirs; an old sign-in is no reason to throw it away. */
    return rc == RC_INVALID_JSON || status == 401 || status == 403 ? -1 : 0;
}

void achv_unsent_send(void) {
    achv_acc_t a = achv_acc();
    unsent_t u;
    while (a.user[0] && a.token[0] && next(a.user, 0, &u)) {
        long long now = clock_valid() ? (long long)time(NULL) : 0, ago = u.at > 0 && now > u.at ? now - u.at : 0;
        rc_api_award_achievement_request_t q = {a.user, a.token, u.id, 0, u.hash, (uint32_t)(ago > 0x7fffffff ? 0x7fffffff : ago)};
        rc_api_host_t host = {achv_host(), NULL};
        rc_api_request_t r;
        char *b = NULL;
        size_t n = 0;
        int ans = 0;
        if (rc_api_init_award_achievement_request_hosted(&r, &q, host.host ? &host : NULL) == RC_OK) ans = achv_award_answer(achv_http(r.url, r.post_data, &b, &n), b, n);
        rc_api_destroy_request(&r);
        free(b);
        if (ans < 0) return;
        if (!ans) fprintf(stderr, "[achievements] %u was refused\n", u.id);
        achv_unsent_done(a.user, u.id);
    }
}
