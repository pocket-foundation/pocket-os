/* SPDX-License-Identifier: AGPL-3.0-only */
/* RetroAchievements of the running game (achv.h): sign in with the kept key, find the game, watch it. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/achv.h"
#include "domains/games/achv_card.h"
#include "domains/games/achv_hash.h"
#include "domains/games/achv_mem.h"
#include "domains/games/achv_req.h"
#include "core/achv_account.h"
#include "core/achv_net.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "core/job1.h"
#include "core/recents.h"
#include "rc_client.h"
#include "rc_consoles.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TRIES     5
#define RETRY_MS  30000
#define SITE_BEGAN 1262304000L   /* 2010: an unlock "before" it was made with the clock not set */
#define NOTICE_ID 101000000u   /* from here on the site's own notices, not achievements */

static const struct { const char *system; uint32_t con; } SYS[] = {
    {"nes", RC_CONSOLE_NINTENDO}, {"snes", RC_CONSOLE_SUPER_NINTENDO}, {"megadrive", RC_CONSOLE_MEGA_DRIVE}, {"genesis", RC_CONSOLE_MEGA_DRIVE},
    {"gb", RC_CONSOLE_GAMEBOY}, {"gbc", RC_CONSOLE_GAMEBOY_COLOR}, {"gba", RC_CONSOLE_GAMEBOY_ADVANCE}, {"psx", RC_CONSOLE_PLAYSTATION}, {"psp", RC_CONSOLE_PSP}, {"dreamcast", RC_CONSOLE_DREAMCAST},
    {"n64", RC_CONSOLE_NINTENDO_64},
};

enum { OFF = 0, HASHING, MEMORY, WAITING, ASKING, ON, NONE };   /* NONE: nothing to do for this game */

static struct {
    int         st, tries, dirty;
    uint32_t    con, next;                 /* SDL ticks of the next try */
    rc_client_t *cl;
    char        key[80], hash[33], user[64], token[64];
    int         got, all;
    void       *keep; size_t keep_n;       /* progress of a state loaded before the achievements were here */
    void     *(*mem)(unsigned); size_t (*mem_size)(unsigned);
} A;
static achv_why_t g_why;                   /* of the running game while A.st says it is not followed */

uint32_t achv_console(const char *system) {
    for (unsigned i = 0; system && i < sizeof(SYS) / sizeof(SYS[0]); ++i) if (!strcmp(SYS[i].system, system)) return SYS[i].con;
    return 0;
}

int achv_wanted(const char *system) {
    g_why = ACHV_NO_SYSTEM;
    if (!achv_console(system) || (dev_snapshot_active() && !achv_host())) return 0;
    achv_acc_t a = achv_acc();
    g_why = !a.user[0] ? ACHV_SIGN_IN : a.old ? ACHV_OLD_KEY : recents_paused() ? ACHV_PRIVATE : ACHV_CHECKING;
    return g_why == ACHV_CHECKING;
}

/* ---- the card file ---- */

typedef struct { char key[80], user[64]; int points; achv_set_t s; } save_t;
static void save_run(void *p) { save_t *j = p; achv_data_save(j->key, j->user, &j->s); achv_acc_points(j->points); }
static void save_drop(void *p) { achv_data_free(&((save_t *)p)->s); }
static job1_t W = {.name = "achv-save", .stack = 1 << 18, .size = sizeof(save_t), .run = save_run, .drop = save_drop};

static void collect(achv_set_t *s) {
    memset(s, 0, sizeof(*s));
    rc_client_achievement_list_t *l = rc_client_create_achievement_list(A.cl, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
    int n = 0;
    for (uint32_t b = 0; l && b < l->num_buckets; ++b) n += (int)l->buckets[b].num_achievements;
    s->v = n ? calloc((size_t)n, sizeof(*s->v)) : NULL;
    for (uint32_t b = 0; s->v && b < l->num_buckets; ++b)
        for (uint32_t i = 0; i < l->buckets[b].num_achievements; ++i) {
            const rc_client_achievement_t *a = l->buckets[b].achievements[i];
            if (a->id >= NOTICE_ID) continue;
            achv_item_t *o = &s->v[s->n++];
            o->id = a->id; o->points = (int)a->points;
            o->at = !a->unlocked ? 0 : a->unlock_time > SITE_BEGAN ? (long long)a->unlock_time : 1;
            str_copy(o->badge, sizeof(o->badge), a->badge_name);
            str_copy(o->title, sizeof(o->title), a->title ? a->title : "");
            str_copy(o->text, sizeof(o->text), a->description ? a->description : "");
            s->got += o->at != 0;
        }
    if (l) rc_client_destroy_achievement_list(l);
    s->all = s->n;
    achv_data_order(s);
}

static int save_now(int wait) {
    static save_t j;
    save_t old;
    if (job1_take(&W, &old)) save_drop(&old);
    if (job1_inflight(&W, NULL)) { if (!wait) return 0; job1_stop(&W); }
    memset(&j, 0, sizeof(j));
    str_copy(j.key, sizeof(j.key), A.key); str_copy(j.user, sizeof(j.user), A.user);
    const rc_client_user_t *u = rc_client_get_user_info(A.cl);
    j.points = u ? (int)(u->score + u->score_softcore) : achv_acc().points;
    collect(&j.s);
    A.got = j.s.got; A.all = j.s.all; A.dirty = 0;
    if (!j.s.v) return 1;
    if (wait || job1_submit(&W, &j) != 0) { save_run(&j); save_drop(&j); }
    return 1;
}

/* The pictures that are not on the card yet. */
static void pictures(void) {
    rc_client_achievement_list_t *l = rc_client_create_achievement_list(A.cl, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
    char **v = NULL, p[720], url[256];
    int n = 0, cap = 0;
    for (uint32_t b = 0; l && b < l->num_buckets; ++b)
        for (uint32_t i = 0; i < l->buckets[b].num_achievements; ++i) {
            const rc_client_achievement_t *a = l->buckets[b].achievements[i];
            if (a->id >= NOTICE_ID || !a->badge_name[0] || strpbrk(a->badge_name, "/.")) continue;
            if (access(achv_pic_path(a->badge_name, p, sizeof(p)), F_OK) == 0) continue;
            if (rc_client_achievement_get_image_url(a, RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED, url, sizeof(url)) != RC_OK) continue;
            if (n == cap) { char **w = realloc(v, (size_t)(cap += 64) * 2 * sizeof(*w)); if (!w) break; v = w; }
            v[n * 2] = strdup(url); v[n * 2 + 1] = strdup(p);
            if (!v[n * 2] || !v[n * 2 + 1]) { free(v[n * 2]); free(v[n * 2 + 1]); break; }
            ++n;
        }
    if (l) rc_client_destroy_achievement_list(l);
    if (n) achv_req_pictures(v, n); else free(v);
}

/* ---- what the library calls ---- */

static uint32_t cb_mem(uint32_t a, uint8_t *buf, uint32_t n, rc_client_t *c) { (void)c; return achv_mem_read(a, buf, n); }
static void cb_send(const rc_api_request_t *r, rc_client_server_callback_t cb, void *d, rc_client_t *c) { (void)c; achv_req_send(r, cb, d, A.user, A.hash); }

static void cb_event(const rc_client_event_t *e, rc_client_t *c) {
    (void)c;
    if (e->type == RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED && e->achievement && e->achievement->id < NOTICE_ID) {
        ++A.got;   /* first: the card says the new number */
        if (!achv_acc().quiet) achv_card_push(e->achievement->title, (int)e->achievement->points, e->achievement->badge_name);
        A.dirty = 1;
    } else if (e->type == RC_CLIENT_EVENT_SERVER_ERROR && e->server_error)
        fprintf(stderr, "[achievements] %s: %s\n", e->server_error->api ? e->server_error->api : "?", e->server_error->error_message ? e->server_error->error_message : "?");
}

static void later(int result, const char *msg) {
    fprintf(stderr, "[achievements] not now: %s\n", msg ? msg : rc_error_str(result));
    A.st = ++A.tries < TRIES ? WAITING : NONE;
    g_why = ACHV_NO_NET;
    A.next = SDL_GetTicks() + RETRY_MS;
}

static void cb_loaded(int rc, const char *msg, rc_client_t *c, void *u) {
    (void)u;
    if (rc == RC_ABORTED) return;
    if (rc == RC_NO_GAME_LOADED) { A.st = NONE; g_why = ACHV_NO_SET; return; }   /* the site does not know this file */
    if (rc != RC_OK) { later(rc, msg); return; }
    A.st = ON;
    if (A.keep) { rc_client_deserialize_progress_sized(c, A.keep, A.keep_n); free(A.keep); A.keep = NULL; }
    save_now(0);
    pictures();
    g_why = A.all > 0 ? ACHV_COUNTS : ACHV_NO_SET;
    if (A.all > 0 && !achv_acc().quiet) achv_card_begin(A.got, A.all, achv_req_offline());
    fprintf(stderr, "[achievements] watching, %d of %d%s\n", A.got, A.all, achv_req_offline() ? ", offline" : "");
}

static void cb_login(int rc, const char *msg, rc_client_t *c, void *u) {
    (void)u;
    if (rc == RC_ABORTED) return;
    if (rc == RC_INVALID_CREDENTIALS || rc == RC_EXPIRED_TOKEN || rc == RC_ACCESS_DENIED) { achv_acc_old(); A.st = NONE; g_why = ACHV_OLD_KEY; return; }
    if (rc != RC_OK) { later(rc, msg); return; }
    rc_client_begin_load_game(c, A.hash, cb_loaded, NULL);
}

/* ---- from the emulator ---- */

void achv_begin(const achv_game_t *g) {
    achv_acc_t a = achv_acc();
    memset(&A, 0, sizeof(A));
    A.con = achv_console(g->system);
    A.mem = g->mem; A.mem_size = g->mem_size;
    str_copy(A.user, sizeof(A.user), a.user); str_copy(A.token, sizeof(A.token), a.token);
    achv_key(g->system, g->path, A.key, sizeof(A.key));
    achv_agent(g->core, g->version);
    A.st = achv_hash_start(A.con, g->file, g->data, g->size) == 0 ? HASHING : NONE;
    if (A.st == NONE) g_why = ACHV_NO_FILE;
}

static void ask(void) {
    if (!A.cl) {
        A.cl = rc_client_create(cb_mem, cb_send);
        if (!A.cl) { A.st = NONE; return; }
        rc_client_set_hardcore_enabled(A.cl, 0);
        rc_client_set_event_handler(A.cl, cb_event);
        if (achv_host()) rc_client_set_host(A.cl, achv_host());
    }
    A.st = ASKING;
    if (rc_client_get_user_info(A.cl)) rc_client_begin_load_game(A.cl, A.hash, cb_loaded, NULL);
    else rc_client_begin_login_with_token(A.cl, A.user, A.token, cb_login, NULL);
}

void achv_tick(int playing) {
    uint32_t now = SDL_GetTicks();
    if (A.st == OFF || A.st == NONE) { achv_req_answers(); return; }
    if (A.st == HASHING && achv_hash_take(A.hash)) { A.st = A.hash[0] ? MEMORY : NONE; A.next = now; if (A.st == NONE) g_why = ACHV_NO_FILE; }
    if (A.st == MEMORY && (int32_t)(now - A.next) >= 0) {   /* some emulators have none in the first moments */
        if (achv_mem_open(A.con, A.mem, A.mem_size)) { A.tries = 0; ask(); }
        else if (++A.tries > 20) { A.st = NONE; g_why = ACHV_NO_FILE; }
        else A.next = now + 1000;
    }
    if (A.st == WAITING && (int32_t)(now - A.next) >= 0) ask();
    achv_req_answers();
    if (!A.cl) return;
    if (!playing) rc_client_idle(A.cl);
    if (A.dirty) save_now(0);
}

void achv_frame(void) { if (A.st == ON) rc_client_do_frame(A.cl); }
void achv_reset(void) { if (A.st == ON) rc_client_reset(A.cl); }
bool achv_env(unsigned cmd, void *data) { return achv_mem_env(cmd, data); }

/* A request that is dropped may still tell of an error; the library calls the handler without looking, so never NULL. */
static void no_event(const rc_client_event_t *e, rc_client_t *c) { (void)e; (void)c; }

void achv_end(void) {
    if (A.cl) {
        if (A.st == ON) save_now(1);
        rc_client_set_event_handler(A.cl, no_event);
        achv_req_drop();
        rc_client_destroy(A.cl);
    }
    free(A.keep);
    memset(&A, 0, sizeof(A));
    g_why = ACHV_NO_SYSTEM;
    achv_card_clear();
    achv_mem_close();
}

achv_why_t achv_why(void) { return g_why; }

const char *achv_why_value(void) {
    static const char *const T[] = {"", "Sign in", "Sign in again", "Incognito", "Checking...", "", "None for this game", "Not for this file", "No connection"};
    static char v[32];
    if (g_why != ACHV_COUNTS) return T[g_why];
    snprintf(v, sizeof(v), "%d of %d%s", A.got, A.all, achv_req_offline() ? " \xC2\xB7 Offline" : "");
    return v;
}

const char *achv_why_say(void) {
    static const char *const T[] = {"", "Sign in under Settings, Games & apps", "Sign in again under Settings, Games & apps", "Incognito is on, so nothing is sent",
        "Asking the site about this game", "", "The site has none for this version of the game", "This kind of file can't be recognised", "Trying again"};
    return T[g_why];
}

void achv_retry(void) {
    if (g_why != ACHV_NO_NET || !A.hash[0] || (A.st != WAITING && A.st != NONE)) return;
    A.tries = 0; A.st = WAITING; A.next = SDL_GetTicks();
    g_why = ACHV_CHECKING;
}

void *achv_progress(size_t *n) {
    size_t s = A.st == ON ? rc_client_progress_size(A.cl) : 0;
    void *b = s ? malloc(s) : NULL;
    if (b && rc_client_serialize_progress_sized(A.cl, b, s) != RC_OK) { free(b); b = NULL; }
    *n = b ? s : 0;
    return b;
}

void achv_progress_set(const void *buf, size_t n) {
    if (A.st == ON) { rc_client_deserialize_progress_sized(A.cl, buf, buf ? n : 0); return; }
    free(A.keep);
    A.keep = NULL; A.keep_n = 0;
    if (A.st == OFF || A.st == NONE || !buf || !n || !(A.keep = malloc(n))) return;
    memcpy(A.keep, buf, n);
    A.keep_n = n;
}

int achv_count(int *got, int *all) { *got = A.got; *all = A.all; return A.st == ON && A.all > 0; }
const char *achv_running_key(void) { if (A.st == ON && A.dirty) save_now(1); return A.key; }
