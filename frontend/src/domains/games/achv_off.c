/* SPDX-License-Identifier: AGPL-3.0-only */
/* The job that gets the achievements of all games for playing without Wi-Fi (achv_off.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/achv_off.h"
#include "domains/games/achv.h"
#include "domains/games/achv_hash.h"
#include "domains/games/achv_keep.h"
#include "domains/games/achv_off_ask.h"
#include "domains/games/achv_off_list.h"
#include "domains/games/games_archive.h"
#include "domains/games/games_library.h"
#include "core/achv_account.h"
#include "core/achv_net.h"
#include "core/dev_mode.h"
#include "core/job1.h"
#include "core/recents.h"
#include "core/sys_hw.h"
#include "core/wake.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SAVE_EVERY 20        /* games */
#define RETRY_MS   60000
#define RETRIES    5         /* then it waits for the player */
#define SEND_MS    60000u    /* how often what waits for Wi-Fi is tried */

typedef struct { uint64_t key; int sys; char *path; } rom_t;
enum { J_LOOK = 0, J_GET, J_DROP };
typedef struct { int kind, con, again, n, got, end; rom_t *v; char user[64]; } ojob_t;   /* end: AOA_* it ended with */

static achv_off_t   S = {.at = -1, .left_s = -1};
static SDL_SpinLock g_lk;
static SDL_mutex   *g_mx;
static SDL_cond    *g_cv;
static int          g_pause, g_stop, g_hold, g_retry;   /* under g_mx */

#define WITH_S(...) do { SDL_AtomicLock(&g_lk); __VA_ARGS__; SDL_AtomicUnlock(&g_lk); } while (0)

static void say(achv_off_state_t st) { WITH_S(S.st = st); wake_ui(); }

/* ---- the worker ---- */

static int stopped(void) { SDL_LockMutex(g_mx); int s = g_stop; SDL_UnlockMutex(g_mx); return s; }

/* Stays here while a game runs or the player paused it. 1 = stop. */
static int gate(void) {
    int said = 0;
    SDL_LockMutex(g_mx);
    while (!g_stop && (g_pause || g_hold)) {
        if (!said || said != 1 + g_pause) {
            said = 1 + g_pause;
            SDL_UnlockMutex(g_mx);
            aol_save();
            say(AO_PAUSED);
            SDL_LockMutex(g_mx);
            continue;
        }
        SDL_CondWait(g_cv, g_mx);
    }
    int s = g_stop;
    SDL_UnlockMutex(g_mx);
    if (said && !s) { achv_agent(NULL, NULL); say(AO_RUN); }   /* the game had set its own */
    return s;
}

static void breathe(int ms) {
    Uint32 from = SDL_GetTicks(), t;
    SDL_LockMutex(g_mx);
    while (!g_stop && (t = SDL_GetTicks() - from) < (Uint32)ms) SDL_CondWaitTimeout(g_cv, g_mx, (Uint32)ms - t);
    SDL_UnlockMutex(g_mx);
    gate();
}

/* No answer: a minute, a few times, then until the player says so. 1 = stop. */
static int no_net(int tries) {
    aol_save();
    say(AO_NO_NET);
    Uint32 from = SDL_GetTicks();
    SDL_LockMutex(g_mx);
    g_retry = 0;
    while (!g_stop && !g_retry && !(tries < RETRIES && SDL_GetTicks() - from >= RETRY_MS)) {
        if (tries < RETRIES) SDL_CondWaitTimeout(g_cv, g_mx, 1000);
        else SDL_CondWait(g_cv, g_mx);
    }
    int s = g_stop;
    SDL_UnlockMutex(g_mx);
    if (!s) say(AO_RUN);
    return s;
}

/* A game moves from one count to the other. */
static void set(aol_t *e, int sys, char st) {
    if (e->st == st) return;
    int was_all = e->st == 'h' || e->st == 'r', was = e->st == 'r', is_all = st == 'h' || st == 'r', is = st == 'r';
    WITH_S(achv_off_sys_t *y = &S.sys[sys]; y->all += is_all - was_all; y->none -= is_all - was_all; y->ready += is - was; S.all += is_all - was_all; S.ready += is - was);
    e->st = st;
    aol_touch();
}

static void fingerprint(aol_t *e, const char *folder, const char *exts, const char *path) {
    void *data = NULL;
    size_t n = 0;
    if (games_archive_is_archive(path)) {
        char x[128];
        size_t k = 0;
        for (const char *p = exts; *p && k + 1 < sizeof(x); ++p) if (*p != '.') x[k++] = *p;
        x[k] = '\0';
        if (!(data = games_archive_load(path, x, &n))) { e->hash[0] = '\0'; return; }
    }
    achv_hash_file(achv_console(folder), path, data, n, e->hash);
    free(data);
}

/* Which games of this system the site knows. Returns how many are to be asked for. */
static int sort_out(ojob_t *j, int sys) {
    const game_console_t *c = games_lib_console(S.sys[sys].con);
    int todo = 0, k = 0, see = 0, seen = 0;
    for (int i = 0; i < j->n; ++i) see += j->v[i].sys == sys;
    WITH_S(S.seen = 0; S.see = see);
    for (int i = 0; i < j->n; ++i) {
        struct stat st;
        if (j->v[i].sys != sys) continue;
        if (gate()) return -1;
        WITH_S(S.seen = seen);
        ++seen;
        wake_ui();
        aol_t *e = aol_add(j->v[i].key);
        if (!e || stat(j->v[i].path, &st) != 0) continue;
        uint32_t size = (uint32_t)st.st_size, at = (uint32_t)st.st_mtime;
        if (e->size != size || e->mtime != at || (!e->hash[0] && e->st != 'n')) {
            fingerprint(e, c->folder, c->exts, j->v[i].path);
            set(e, sys, 'h');   /* another file under the same name */
            e->size = size; e->mtime = at;
            aol_touch();
            if (++k % SAVE_EVERY == 0) aol_save();
        }
        e->game = aoa_game(e->hash);
        if (!e->hash[0]) set(e, sys, 'n');
        else if (!e->game) set(e, sys, 'u');
        else if (e->st == 'e' && !j->again) continue;   /* asked before: an empty page */
        else if (!j->again && achv_keep_has(e->hash, j->user)) set(e, sys, 'r');
        else { if (!j->again || !achv_keep_has(e->hash, j->user)) set(e, sys, 'h'); ++todo; }
    }
    WITH_S(S.see = 0);
    wake_ui();
    return todo;
}

/* Asks until there is an answer. AOA_*, or -1 = stop. */
static int ask(const aol_t *e, uint32_t con) {
    for (int t = 1;; ++t) {
        if (gate()) return -1;
        int rc = e ? aoa_get(e->hash, e->game) : aoa_system(con);
        if (rc != AOA_NET) return rc;
        if (stopped() || no_net(t)) return -1;
    }
}

static int waits_in(int sys) { int n; WITH_S(n = S.sys[sys].all - S.sys[sys].ready); return n; }

static int get_system(ojob_t *j, int sys, long long *ms, int *asked) {
    WITH_S(S.at = sys; S.todo = 0);
    wake_ui();
    int rc = ask(NULL, achv_console(games_lib_console(S.sys[sys].con)->folder));
    if (rc != AOA_OK) return rc;
    int todo = sort_out(j, sys);
    if (todo < 0) return -1;
    WITH_S(S.todo = todo);
    wake_ui();
    for (int i = 0; i < j->n && todo > 0; ++i) {
        aol_t *e = j->v[i].sys == sys ? aol_find(j->v[i].key) : NULL;
        if (!e || !e->game || !(e->st == 'h' || (j->again && e->st == 'r'))) continue;
        Uint32 from = SDL_GetTicks();
        rc = !j->again && achv_keep_has(e->hash, j->user) ? AOA_OK : ask(e, 0);   /* twice on the card */
        if (rc == AOA_NONE) set(e, sys, 'e');
        else if (rc == AOA_OK) { set(e, sys, 'r'); ++j->got; }
        else return rc;
        --todo;
        WITH_S(S.todo = todo);
        Uint32 took = SDL_GetTicks() - from;
        if (took < 20000) { *ms += took; ++*asked; }
        int later = 0;
        if (j->con < 0) for (int s = 0; s < S.n; ++s) if (s != sys) later += waits_in(s);
        WITH_S(S.left_s = *asked >= 5 ? (int)(*ms / *asked * (todo + later) / 1000) : -1);
        if (j->got % SAVE_EVERY == 0) aol_save();
        wake_ui();
    }
    return AOA_OK;
}

static void look(ojob_t *j) {
    int all[ACHV_OFF_SYS] = {0}, ready[ACHV_OFF_SYS] = {0}, none[ACHV_OFF_SYS] = {0};
    for (int i = 0; i < j->n; ++i) {
        const aol_t *e = aol_find(j->v[i].key);
        char st = e ? e->st : 'h';
        int s = j->v[i].sys;
        if (st != 'h' && st != 'r') ++none[s]; else { ++all[s]; ready[s] += st == 'r'; }
    }
    WITH_S(S.all = S.ready = 0; for (int s = 0; s < S.n; ++s) { S.sys[s].all = all[s]; S.sys[s].ready = ready[s]; S.sys[s].none = none[s]; S.all += all[s]; S.ready += ready[s]; });
}

static void run(void *p) {
    ojob_t *j = p;
    long long ms = 0;
    int asked = 0;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    aol_load(j->user);
    look(j);
    j->end = AOA_OK;
    if (j->kind == J_GET) {
        say(AO_RUN);
        achv_agent(NULL, NULL);
        aoa_wait = breathe;
        achv_unsent_send();   /* first what the site does not know yet, or it would call it locked */
        int open[ACHV_OFF_SYS];   /* on with what is not finished, then a look for new games in the rest */
        for (int s = 0; s < S.n; ++s) open[s] = waits_in(s) > 0;
        for (int turn = 1; turn >= 0; --turn)
            for (int s = 0; s < S.n && j->end == AOA_OK; ++s)
                if (open[s] == turn && (j->con < 0 || S.sys[s].con == j->con)) j->end = get_system(j, s, &ms, &asked);
        aoa_free();
    } else if (j->kind == J_DROP) {
        for (int i = 0; i < j->n; ++i) {
            aol_t *e = j->con < 0 || S.sys[j->v[i].sys].con == j->con ? aol_find(j->v[i].key) : NULL;
            if (e && e->st == 'r') { achv_keep_drop(e->hash); set(e, j->v[i].sys, 'h'); }
        }
    }
    aol_save();
    aol_free();
    for (int i = 0; i < j->n; ++i) free(j->v[i].path);
    free(j->v);
    j->v = NULL;
    WITH_S(S.at = -1; S.see = S.todo = 0; S.left_s = -1; S.st = AO_IDLE);
}

static job1_t W = {.name = "achv-offline", .stack = 1 << 20, .size = sizeof(ojob_t), .run = run};

/* ---- main thread ---- */

static int begin(int kind, int con, int again) {
    achv_acc_t a = achv_acc();
    if (!a.user[0] || (dev_snapshot_active() && !achv_host()) || job1_inflight(&W, NULL)) return -1;
    if (!g_mx) { g_mx = SDL_CreateMutex(); g_cv = SDL_CreateCond(); }
    if (!g_mx || !g_cv) return -1;
    job1_take(&W, NULL);
    games_lib_ensure();
    ojob_t j = {.kind = kind, .con = con, .again = again};
    snprintf(j.user, sizeof(j.user), "%s", a.user);
    int total = 0, n = 0;
    achv_off_sys_t y[ACHV_OFF_SYS] = {{0}};
    for (int c = 0; c < GAMES_CON_COUNT && n < ACHV_OFF_SYS; ++c)
        if (achv_console(games_lib_console(c)->folder) && games_lib_rom_count(c) > 0) { y[n++].con = c; total += games_lib_rom_count(c); }
    j.v = calloc((size_t)total + 1, sizeof(*j.v));
    if (!j.v) return -1;
    for (int s = 0; s < n; ++s) {
        int k;
        const game_rom_t *r = games_lib_roms(y[s].con, &k);
        for (int i = 0; i < k && j.n < total; ++i) {
            rom_t *o = &j.v[j.n];
            if (!(o->path = strdup(r[i].path))) continue;
            o->sys = s; o->key = aol_key(games_lib_console(y[s].con)->folder, r[i].path);
            ++j.n;
        }
    }
    int same;   /* the numbers stay on screen while they are counted again */
    WITH_S(same = S.n == n; for (int s = 0; s < n && same; ++s) same = S.sys[s].con == y[s].con;
           if (!same) { memcpy(S.sys, y, sizeof(y)); S.n = n; S.all = S.ready = 0; }
           S.st = same && S.all ? AO_IDLE : AO_LOOK; S.at = -1; S.see = S.todo = 0; S.left_s = -1);
    g_pause = g_stop = 0;
    if (kind == J_GET) WITH_S(S.st = AO_RUN);
    if (job1_submit(&W, &j) == 0) return 0;
    for (int i = 0; i < j.n; ++i) free(j.v[i].path);
    free(j.v);
    WITH_S(S.st = AO_IDLE);
    return -1;
}

achv_off_t achv_off(void) { achv_off_t s; WITH_S(s = S); return s; }
void achv_off_look(void) { begin(J_LOOK, -1, 0); }
int  achv_off_start(int con, int again) { return begin(J_GET, con, again); }
int  achv_off_drop(int con) { return begin(J_DROP, con, 0); }

static void flag(int *f, int v) {
    if (!g_mx) return;
    SDL_LockMutex(g_mx);
    *f = v;
    if (f == &g_pause) g_retry = !v;
    SDL_CondBroadcast(g_cv);
    SDL_UnlockMutex(g_mx);
}

void achv_off_pause(int on) { flag(&g_pause, on); WITH_S(if (on && S.st == AO_RUN) S.st = AO_PAUSED); }
void achv_off_stop(void) { flag(&g_stop, 1); }
int  achv_off_running(void) { achv_off_state_t s; WITH_S(s = S.st); return s == AO_RUN; }

const char *achv_off_tick(int game_open, int *bad) {
    static Uint32 sent;
    static char m[64];
    ojob_t j;
    if (game_open != g_hold) { if (g_mx) flag(&g_hold, game_open); else g_hold = game_open; }
    Uint32 now = SDL_GetTicks();
    if (!game_open && now - sent >= SEND_MS) {
        sent = now;
        if (sys_hw_wifi_state() == 1 && !recents_paused() && achv_acc().user[0] && !achv_acc().old) achv_send_waiting();   /* nothing when nothing waits */
    }
    *bad = 0;
    if (!job1_take(&W, &j) || j.kind != J_GET) return NULL;
    if (j.end == AOA_KEY) { achv_acc_old(); *bad = 1; return "Sign in again to RetroAchievements"; }
    if (j.end == AOA_CARD) { *bad = 1; return "The card is full or can't be written"; }
    if (j.end != AOA_OK) return NULL;   /* stopped by the player */
    if (j.got) snprintf(m, sizeof(m), "%d game%s ready for offline achievements", j.got, j.got == 1 ? "" : "s");
    else snprintf(m, sizeof(m), "Nothing new, all is ready");
    return m;
}
