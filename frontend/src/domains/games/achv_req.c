/* SPDX-License-Identifier: AGPL-3.0-only */
/* The queue of requests to retroachievements.org while a game runs (achv_req.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/achv_req.h"
#include "domains/games/achv_keep.h"
#include "core/achv_account.h"
#include "core/achv_net.h"
#include "core/clock.h"
#include "core/fsx.h"
#include "core/wake.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct req {
    struct req *next;
    char *url, *post, *body;
    size_t len;
    int status, done, dead;       /* dead: nobody waits for the answer any more */
    unsigned award;               /* the achievement this one reports, 0 = another request */
    char user[64], hash[36];
    rc_client_server_callback_t cb;
    void *data;
} req_t;

static SDL_mutex  *g_mx;
static SDL_cond   *g_cv;
static SDL_Thread *g_th;
static req_t      *g_q;           /* oldest first; an answered one stays until it is taken */
static char      **g_pics;
static int         g_npics;
static SDL_atomic_t g_rev;
static SDL_atomic_t g_off;        /* the game was started from what the card keeps (achv_keep.h) */

static void pics_free(char **v, int n) { for (int i = 0; i < n * 2; ++i) free(v[i]); free(v); }
static void req_free(req_t *q) { free(q->url); free(q->post); free(q->body); free(q); }

static int no_answer(const req_t *q) {   /* nobody there, the site is down, or the login page of a Wi-Fi network */
    return q->status <= 0 || q->status >= 500 || !q->body || q->body[strspn(q->body, " \t\r\n")] != '{';
}

/* A game starts with three requests. When the first gets no answer all three come from the card, if it has them:
 * asking again for each would take half a minute on a network without internet. */
static void begin(req_t *q, int kind) {
    if (kind == 1) SDL_AtomicSet(&g_off, 0);
    if (!SDL_AtomicGet(&g_off)) {
        q->status = achv_http(q->url, q->post, &q->body, &q->len);
        if (!no_answer(q)) { if (q->status == 200) achv_keep_answer(kind, q->hash, q->user, q->body, q->len); return; }
    }
    achv_acc_t a = achv_acc();
    size_t n;
    char *b = strcmp(a.user, q->user) ? NULL : achv_keep_give(kind, q->hash, a.user, a.token, a.points, &n);
    if (!b) return;
    free(q->body);
    q->body = b; q->len = n; q->status = 200;
    SDL_AtomicSet(&g_off, 1);
}

/* On the card before it is sent, off it again when they have it. */
static void talk(req_t *q) {
    int kind = achv_keep_kind(q->post);
    if (kind) { begin(q, kind); return; }
    if (q->award) {
        achv_unsent_add(q->user, q->award, q->hash);
        achv_keep_add(q->hash, q->user, q->award, clock_valid() ? (long long)time(NULL) : 1);
    }
    q->status = achv_http(q->url, q->post, &q->body, &q->len);
    if (!no_answer(q)) SDL_AtomicSet(&g_off, 0);   /* back again */
    if (q->award && achv_award_answer(q->status, q->body, q->len) >= 0) achv_unsent_done(q->user, q->award);
}

static int worker(void *arg) {
    (void)arg;
    SDL_LockMutex(g_mx);
    for (;;) {
        req_t *q = g_q;
        while (q && q->done) q = q->next;
        if (q) {
            SDL_UnlockMutex(g_mx);
            talk(q);
            SDL_LockMutex(g_mx);
            q->done = 1;
            wake_ui();
        } else if (g_pics) {
            char **v = g_pics;
            int n = g_npics;
            g_pics = NULL; g_npics = 0;
            SDL_UnlockMutex(g_mx);
            achv_fetch(v, n);
            pics_free(v, n);
            SDL_AtomicAdd(&g_rev, 1);
            wake_ui();
            SDL_LockMutex(g_mx);
        } else SDL_CondWait(g_cv, g_mx);
    }
    return 0;
}

static int ready(void) {
    if (g_th) return 1;
    if (!g_mx) g_mx = SDL_CreateMutex();
    if (!g_cv) g_cv = SDL_CreateCond();
    g_th = g_mx && g_cv ? SDL_CreateThreadWithStackSize(worker, "achievements", 1 << 18, NULL) : NULL;
    return g_th != NULL;
}

void achv_req_send(const rc_api_request_t *r, rc_client_server_callback_t cb, void *data, const char *user, const char *hash) {
    req_t *q = ready() ? calloc(1, sizeof(*q)) : NULL;
    if (q) { q->url = strdup(r->url); q->post = r->post_data ? strdup(r->post_data) : NULL; }
    if (!q || !q->url || (r->post_data && !q->post)) {
        rc_api_server_response_t s = {"", 0, RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR};
        if (q) req_free(q);
        cb(&s, data);
        return;
    }
    const char *a = q->post && strstr(q->post, "r=awardachievement&") ? strstr(q->post, "&a=") : NULL;
    if (a) q->award = (unsigned)strtoul(a + 3, NULL, 10);
    str_copy(q->user, sizeof(q->user), user); str_copy(q->hash, sizeof(q->hash), hash);
    q->cb = cb; q->data = data;
    SDL_LockMutex(g_mx);
    req_t **p = &g_q;
    while (*p) p = &(*p)->next;
    *p = q;
    SDL_CondSignal(g_cv);
    SDL_UnlockMutex(g_mx);
}

int achv_req_answers(void) {
    int n = 0;
    while (g_mx) {
        SDL_LockMutex(g_mx);
        req_t *q = g_q && g_q->done ? g_q : NULL;
        if (q) g_q = q->next;
        SDL_UnlockMutex(g_mx);
        if (!q) break;
        rc_api_server_response_t s = {q->body ? q->body : "", q->len, q->status > 0 ? q->status : RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR};
        if (!q->dead) { q->cb(&s, q->data); ++n; }   /* may send the next one */
        req_free(q);
    }
    return n;
}

void achv_req_drop(void) {
    if (!g_mx) return;
    for (;;) {   /* one at a time: the library may answer with another request */
        rc_api_server_response_t s = {"", 0, RC_API_SERVER_RESPONSE_CLIENT_ERROR};
        SDL_LockMutex(g_mx);
        req_t *q = g_q;
        while (q && q->dead) q = q->next;
        rc_client_server_callback_t cb = q ? q->cb : NULL;
        void *data = q ? q->data : NULL;
        if (q) q->dead = 1;
        SDL_UnlockMutex(g_mx);
        if (!cb) break;
        cb(&s, data);
    }
    SDL_LockMutex(g_mx);
    char **v = g_pics;
    int n = g_npics;
    g_pics = NULL; g_npics = 0;
    SDL_UnlockMutex(g_mx);
    if (v) pics_free(v, n);
}

void achv_req_pictures(char **pairs, int n) {
    if (n <= 0 || !ready()) { pics_free(pairs, n); return; }
    SDL_LockMutex(g_mx);
    char **old = g_pics;
    int on = g_npics;
    g_pics = pairs; g_npics = n;
    SDL_CondSignal(g_cv);
    SDL_UnlockMutex(g_mx);
    if (old) pics_free(old, on);
}

int achv_req_offline(void) { return SDL_AtomicGet(&g_off); }
unsigned achv_req_pictures_rev(void) { return (unsigned)SDL_AtomicGet(&g_rev); }
