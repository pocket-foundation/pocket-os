/* SPDX-License-Identifier: AGPL-3.0-only */
/* The achievements of a game kept for playing without Wi-Fi (achv_keep.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/achv_keep.h"
#include "core/achv_account.h"
#include "core/achv_net.h"
#include "core/fsx.h"
#include "rc_api_runtime.h"
#include "rc_api_user.h"

#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

#define MAX_GOT 2000
#define MAX_RAW (16u << 20)
#define MAGIC   0x314f4b50u   /* "PKO1" */
enum { K_LOGIN = 1, K_SETS, K_SESSION };

static SDL_mutex   *g_mx;     /* the game's worker and the one of Emulation settings write here */
static SDL_SpinLock g_once;

static void lock(void) {
    SDL_AtomicLock(&g_once);
    if (!g_mx) g_mx = SDL_CreateMutex();
    SDL_AtomicUnlock(&g_once);
    SDL_LockMutex(g_mx);
}
static void unlock(void) { SDL_UnlockMutex(g_mx); }

static int path_of(const char *hash, const char *ext, char *out, size_t cap) {
    if (!hash || strlen(hash) != 32 || strspn(hash, "0123456789abcdef") != 32) return 0;
    snprintf(out, cap, "%.560s/offline", achv_dir());
    mkdir(out, 0755);
    snprintf(out, cap, "%.560s/offline/%s.%s", achv_dir(), hash, ext);
    return 1;
}

/* ---- the achievements ---- */

int achv_keep_has_set(const char *hash) {
    char p[640];
    return path_of(hash, "set", p, sizeof(p)) && access(p, F_OK) == 0;
}

int achv_keep_set(const char *hash, const char *body, size_t n) {
    char p[640];
    uLongf z = compressBound((uLong)n);
    unsigned char *b = n && n < MAX_RAW && path_of(hash, "set", p, sizeof(p)) ? malloc(z) : NULL;
    if (!b) return -1;
    uint32_t head[2] = {MAGIC, (uint32_t)n};
    int rc = compress2(b, &z, (const unsigned char *)body, (uLong)n, 6) == Z_OK ? 0 : -1;
    lock();
    if (rc == 0) rc = fsx_write(p, head, sizeof(head), b, z, 0);
    unlock();
    free(b);
    return rc;
}

static char *read_set(const char *hash, size_t *n) {
    char p[640], *out = NULL;
    uint32_t head[2];
    struct stat st;
    FILE *f = path_of(hash, "set", p, sizeof(p)) ? fopen(p, "re") : NULL;
    if (!f) return NULL;
    if (fstat(fileno(f), &st) == 0 && st.st_size > (off_t)sizeof(head) && fread(head, sizeof(head), 1, f) == 1 && head[0] == MAGIC && head[1] < MAX_RAW) {
        size_t zn = (size_t)st.st_size - sizeof(head);
        unsigned char *z = malloc(zn);
        uLongf len = head[1];
        out = malloc((size_t)head[1] + 1);
        if (z && out && fread(z, 1, zn, f) == zn && uncompress((unsigned char *)out, &len, z, (uLong)zn) == Z_OK && len == head[1]) { out[len] = '\0'; *n = len; }
        else { free(out); out = NULL; }
        free(z);
    }
    fclose(f);
    return out;
}

/* ---- what is unlocked ---- */

static int read_got(const char *hash, const char *user, achv_got_t *v, int max) {   /* -1 = nothing known of this player */
    char p[640], line[96], u[64];
    int n = -1;
    FILE *f = path_of(hash, "got", p, sizeof(p)) ? fopen(p, "re") : NULL;
    if (!f) return -1;
    if (fgets(line, sizeof(line), f) && sscanf(line, "1\t%63[^\t\r\n]", u) == 1 && !strcmp(u, user))
        for (n = 0; n < max && fgets(line, sizeof(line), f);) if (sscanf(line, "%u\t%lld", &v[n].id, &v[n].at) == 2) ++n;
    fclose(f);
    return n;
}

static int write_got(const char *hash, const char *user, const achv_got_t *v, int n) {
    char p[640];
    fsx_out_t o;
    FILE *f = path_of(hash, "got", p, sizeof(p)) ? fsx_begin(&o, p) : NULL;
    if (!f) return -1;
    fprintf(f, "1\t%s\n", user);
    for (int i = 0; i < n; ++i) fprintf(f, "%u\t%lld\n", v[i].id, v[i].at);
    return fsx_commit(&o, 0);
}

static int find(const achv_got_t *v, int n, unsigned id) {
    for (int i = 0; i < n; ++i) if (v[i].id == id) return i;
    return -1;
}

int achv_keep_has(const char *hash, const char *user) {
    achv_got_t one;
    return achv_keep_has_set(hash) && read_got(hash, user, &one, 1) >= 0;
}

int achv_keep_got(const char *hash, const char *user, achv_got_t *v, int n) {
    achv_got_t *w = malloc(2 * MAX_GOT * sizeof(*w));
    unsigned id[64];
    long long at[64];
    if (!w) return -1;
    lock();
    int old = read_got(hash, user, w + MAX_GOT, MAX_GOT), m = 0;
    for (int i = 0; i < n && m < MAX_GOT; ++i) {
        if (find(w, m, v[i].id) >= 0) continue;
        int k = v[i].at > 1 ? -1 : find(w + MAX_GOT, old, v[i].id);
        w[m] = v[i];
        if (k >= 0) w[m].at = w[MAX_GOT + k].at;
        if (w[m].at < 1) w[m].at = 1;
        ++m;
    }
    int wait = achv_unsent_of(user, hash, id, at, 64);
    for (int i = 0; i < wait && m < MAX_GOT; ++i) if (find(w, m, id[i]) < 0) w[m++] = (achv_got_t){id[i], at[i] > 0 ? at[i] : 1};
    int rc = write_got(hash, user, w, m);
    unlock();
    free(w);
    return rc;
}

void achv_keep_add(const char *hash, const char *user, unsigned id, long long at) {
    achv_got_t *w = malloc(MAX_GOT * sizeof(*w));
    if (!w) return;
    lock();
    int n = read_got(hash, user, w, MAX_GOT - 1);
    if (n >= 0 && find(w, n, id) < 0) { w[n] = (achv_got_t){id, at > 0 ? at : 1}; write_got(hash, user, w, n + 1); }
    unlock();
    free(w);
}

void achv_keep_drop(const char *hash) {
    char p[640];
    lock();
    if (path_of(hash, "set", p, sizeof(p))) unlink(p);
    if (path_of(hash, "got", p, sizeof(p))) unlink(p);
    unlock();
}

/* ---- the three requests a game starts with ---- */

int achv_keep_kind(const char *post) {
    static const char *const R[] = {"r=login2&", "r=achievementsets&", "r=startsession&"};
    for (int i = 0; post && i < 3; ++i) { const char *p = strstr(post, R[i]); if (p && (p == post || p[-1] == '&')) return i + 1; }
    return 0;
}

void achv_keep_answer(int kind, const char *hash, const char *user, const char *body, size_t n) {
    rc_api_server_response_t s = {body, n, 200};
    if (kind == K_SETS) {
        rc_api_fetch_game_sets_response_t r;
        if (rc_api_process_fetch_game_sets_server_response(&r, &s) == RC_OK && r.response.succeeded && r.num_sets > 0) achv_keep_set(hash, body, n);
        rc_api_destroy_fetch_game_sets_response(&r);
    } else if (kind == K_SESSION) {
        rc_api_start_session_response_t r;
        if (rc_api_process_start_session_server_response(&r, &s) == RC_OK && r.response.succeeded) {
            uint32_t a = r.num_unlocks, b = r.num_hardcore_unlocks, k = 0;
            achv_got_t *v = malloc(((size_t)a + b + 1) * sizeof(*v));
            for (uint32_t i = 0; v && i < a; ++i) v[k++] = (achv_got_t){r.unlocks[i].achievement_id, (long long)r.unlocks[i].when};
            for (uint32_t i = 0; v && i < b; ++i) v[k++] = (achv_got_t){r.hardcore_unlocks[i].achievement_id, (long long)r.hardcore_unlocks[i].when};
            if (v) achv_keep_got(hash, user, v, (int)k);
            free(v);
        }
        rc_api_destroy_start_session_response(&r);
    }
}

static void quoted(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; ++s) { if (*s == '"' || *s == '\\') fputc('\\', f); if ((unsigned char)*s >= ' ') fputc(*s, f); }
    fputc('"', f);
}

char *achv_keep_give(int kind, const char *hash, const char *user, const char *token, int points, size_t *n) {
    char *b = NULL;
    *n = 0;
    if (!kind || !achv_keep_has(hash, user)) return NULL;
    if (kind == K_SETS) return read_set(hash, n);
    FILE *f = open_memstream(&b, n);
    if (!f) return NULL;
    if (kind == K_LOGIN) {
        fputs("{\"Success\":true,\"User\":", f); quoted(f, user);
        fputs(",\"Token\":", f); quoted(f, token);
        fprintf(f, ",\"Score\":0,\"SoftcoreScore\":%d,\"Messages\":0}", points > 0 ? points : 0);
    } else {
        achv_got_t *v = malloc(MAX_GOT * sizeof(*v));
        lock();
        int k = v ? read_got(hash, user, v, MAX_GOT) : 0;
        unlock();
        fputs("{\"Success\":true,\"Unlocks\":[", f);
        for (int i = 0; i < k; ++i) fprintf(f, "%s{\"ID\":%u,\"When\":%lld}", i ? "," : "", v[i].id, v[i].at);
        fprintf(f, "],\"HardcoreUnlocks\":[],\"ServerNow\":%lld}", (long long)time(NULL));
        free(v);
    }
    if (fclose(f) != 0) { free(b); return NULL; }
    return b;
}
