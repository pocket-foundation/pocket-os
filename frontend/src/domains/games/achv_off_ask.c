/* SPDX-License-Identifier: AGPL-3.0-only */
/* The requests of the offline achievements job (achv_off_ask.h). */
#include "domains/games/achv_off_ask.h"
#include "domains/games/achv_keep.h"
#include "core/achv_account.h"
#include "core/achv_net.h"
#include "rc_api_info.h"
#include "rc_api_runtime.h"
#include "rc_api_user.h"

#include <stdlib.h>
#include <string.h>

#define GAP_MS 1000   /* the site asks to be considerate */

typedef struct { char hash[33]; uint32_t game; } known_t;
typedef struct { uint32_t game, all, got; } prog_t;
static uint32_t g_con;
static known_t *g_k; static int g_kn;
static prog_t  *g_p; static int g_pn;      /* -1 = it did not say */
void (*aoa_wait)(int ms);

void aoa_free(void) { free(g_k); free(g_p); g_k = NULL; g_p = NULL; g_kn = g_pn = 0; g_con = 0; }

static int by_hash(const void *a, const void *b) { return strcmp(((const known_t *)a)->hash, ((const known_t *)b)->hash); }
static int by_game(const void *a, const void *b) { uint32_t x = ((const prog_t *)a)->game, y = ((const prog_t *)b)->game; return x < y ? -1 : x > y; }

static int gap(void) { const char *g = achv_host() ? getenv("POCKET_RA_GAP") : NULL; return g ? atoi(g) : GAP_MS; }   /* tests only: their own site */

/* Sends it and frees it. AOA_OK: *s holds an answer in their form (free s->body), whatever it says. */
static int send(rc_api_request_t *r, int made, rc_api_server_response_t *s) {
    char *b = NULL;
    size_t n = 0;
    if (made == RC_OK && aoa_wait) aoa_wait(gap());
    int status = made == RC_OK ? achv_http(r->url, r->post_data, &b, &n) : 0, rc = AOA_OK;
    rc_api_destroy_request(r);
    if (status <= 0 || status == 429 || status >= 500 || !b || b[strspn(b, " \t\r\n")] != '{') rc = AOA_NET;
    else if (status == 401 || status == 403) rc = AOA_KEY;
    *s = (rc_api_server_response_t){b, n, status};
    if (rc != AOA_OK) { free(b); s->body = NULL; }
    return rc;
}

static const rc_api_host_t *host(rc_api_host_t *h) { *h = (rc_api_host_t){achv_host(), NULL}; return h->host ? h : NULL; }

int aoa_system(uint32_t con) {
    if (g_con == con) return AOA_OK;   /* Mega Drive and Genesis are one */
    aoa_free();
    rc_api_host_t h;
    rc_api_request_t r;
    rc_api_server_response_t s;
    rc_api_fetch_hash_library_request_t q = {con};
    int rc = send(&r, rc_api_init_fetch_hash_library_request_hosted(&r, &q, host(&h)), &s);
    if (rc != AOA_OK) return rc;
    rc_api_fetch_hash_library_response_t a;
    rc = rc_api_process_fetch_hash_library_server_response(&a, &s) == RC_OK && a.response.succeeded ? AOA_OK : AOA_NET;
    g_k = rc == AOA_OK ? malloc((a.num_entries + 1) * sizeof(*g_k)) : NULL;
    for (uint32_t i = 0; g_k && i < a.num_entries; ++i) {
        if (!a.entries[i].hash || strlen(a.entries[i].hash) != 32) continue;
        memcpy(g_k[g_kn].hash, a.entries[i].hash, 33);
        g_k[g_kn++].game = a.entries[i].game_id;
    }
    rc_api_destroy_fetch_hash_library_response(&a);
    free((char *)s.body);
    if (!g_k) return AOA_NET;
    qsort(g_k, (size_t)g_kn, sizeof(*g_k), by_hash);

    achv_acc_t me = achv_acc();
    rc_api_fetch_all_user_progress_request_t pq = {me.user, me.token, con};
    rc = send(&r, rc_api_init_fetch_all_user_progress_request_hosted(&r, &pq, host(&h)), &s);
    if (rc != AOA_OK) { aoa_free(); return rc; }
    rc_api_fetch_all_user_progress_response_t p;
    g_pn = -1;
    if (rc_api_process_fetch_all_user_progress_server_response(&p, &s) == RC_OK && p.response.succeeded && (g_p = malloc((p.num_entries + 1) * sizeof(*g_p))) != NULL) {
        for (g_pn = 0; g_pn < (int)p.num_entries; ++g_pn) {
            uint32_t a1 = p.entries[g_pn].num_unlocked_achievements, a2 = p.entries[g_pn].num_unlocked_achievements_hardcore;
            g_p[g_pn] = (prog_t){p.entries[g_pn].game_id, p.entries[g_pn].num_achievements, a1 > a2 ? a1 : a2};
        }
        qsort(g_p, (size_t)g_pn, sizeof(*g_p), by_game);
    }
    rc_api_destroy_fetch_all_user_progress_response(&p);
    free((char *)s.body);
    g_con = con;
    return AOA_OK;
}

static const prog_t *progress(uint32_t game) {
    prog_t q = {game, 0, 0};
    return g_pn > 0 ? bsearch(&q, g_p, (size_t)g_pn, sizeof(*g_p), by_game) : NULL;
}

uint32_t aoa_game(const char *hash) {
    known_t q = {{0}, 0};
    if (!hash[0] || !g_kn) return 0;
    strncpy(q.hash, hash, 32);
    const known_t *k = bsearch(&q, g_k, (size_t)g_kn, sizeof(*g_k), by_hash);
    const prog_t *p = k ? progress(k->game) : NULL;
    return !k || (p && !p->all) ? 0 : k->game;
}

static int unlocks(uint32_t game, int hard, achv_got_t **v, int *n) {
    achv_acc_t me = achv_acc();
    rc_api_host_t h;
    rc_api_request_t r;
    rc_api_server_response_t s;
    rc_api_fetch_user_unlocks_request_t q = {me.user, me.token, game, (uint32_t)hard};
    int rc = send(&r, rc_api_init_fetch_user_unlocks_request_hosted(&r, &q, host(&h)), &s);
    if (rc != AOA_OK) return rc;
    rc_api_fetch_user_unlocks_response_t a;
    rc = rc_api_process_fetch_user_unlocks_server_response(&a, &s) == RC_OK && a.response.succeeded ? AOA_OK : AOA_NET;
    achv_got_t *w = rc == AOA_OK ? realloc(*v, ((size_t)*n + a.num_achievement_ids + 1) * sizeof(*w)) : NULL;
    if (w) { *v = w; for (uint32_t i = 0; i < a.num_achievement_ids; ++i) w[(*n)++] = (achv_got_t){a.achievement_ids[i], 1}; }
    else rc = AOA_NET;
    rc_api_destroy_fetch_user_unlocks_response(&a);
    free((char *)s.body);
    return rc;
}

int aoa_get(const char *hash, uint32_t game) {
    achv_acc_t me = achv_acc();
    rc_api_host_t h;
    rc_api_request_t r;
    rc_api_server_response_t s;
    rc_api_fetch_game_sets_request_t q = {.username = me.user, .api_token = me.token, .game_hash = hash};
    int rc = send(&r, rc_api_init_fetch_game_sets_request_hosted(&r, &q, host(&h)), &s), some = 0;
    if (rc != AOA_OK) return rc;
    rc_api_fetch_game_sets_response_t a;
    int ok = rc_api_process_fetch_game_sets_server_response(&a, &s);
    for (uint32_t i = 0; ok == RC_OK && a.response.succeeded && i < a.num_sets; ++i)
        for (uint32_t k = 0; k < a.sets[i].num_achievements; ++k) some += a.sets[i].achievements[k].category == RC_ACHIEVEMENT_CATEGORY_CORE;
    rc = ok == RC_INVALID_JSON ? AOA_NET : !some ? AOA_NONE : AOA_OK;
    rc_api_destroy_fetch_game_sets_response(&a);
    /* What is unlocked first: with both files there the game counts as ready. */
    const prog_t *p = progress(game);
    achv_got_t *v = NULL;
    int n = 0;
    if (rc == AOA_OK && (g_pn < 0 || (p && p->got))) {
        rc = unlocks(game, 0, &v, &n);
        if (rc == AOA_OK && p && n < (int)p->got) rc = unlocks(game, 1, &v, &n);
    }
    if (rc == AOA_OK && (achv_keep_got(hash, me.user, v, n) != 0 || achv_keep_set(hash, s.body, s.body_length) != 0)) rc = AOA_CARD;
    free(v);
    free((char *)s.body);
    return rc;
}
