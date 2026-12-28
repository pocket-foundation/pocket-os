/* SPDX-License-Identifier: AGPL-3.0-only */
/* Cover art for music: a small texture cache on the render thread and one
 * worker thread that finds, decodes and downscales art (media_artwork_load.c).
 * Nothing is scanned ahead: a texture is requested the first time a screen
 * draws that album, and its arrival wakes the main loop with one SDL event
 * (no polling, no idle redraw). Requests are served newest first so a fast
 * scroll shows the rows that are on screen; the worker sleeps when idle. */
#include "domains/media/media_artwork.h"
#include "domains/media/media_session.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/wake.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLOTS   66     /* 4 big (players, the console panel) + 22 mid (albums wall, panels) + 40 thumbs (rows, lite player) */
#define BIG_MAX 4
#define MID_MAX 22
#define REQ_N   16
#define RES_N   4

enum { ST_FREE = 0, ST_PENDING, ST_READY, ST_NONE, ST_RETRY };

typedef struct { uint64_t key; int size, state; SDL_Texture *tex; Uint32 stamp, retry_at; } slot_t;

static slot_t        g_slot[SLOTS];
static Uint32        g_clock;
static SDL_Renderer *g_r;
static int           g_gen = -1;

static SDL_Thread *g_thread;
static SDL_mutex  *g_mtx;
static SDL_cond   *g_cv;
static int         g_running;
static art_req_t   g_req[REQ_N];
static int         g_nreq;
static art_res_t   g_res[RES_N];
static int         g_nres;
static char        g_cache_dir[600];

static int worker(void *arg) {
    (void)arg;
    SDL_LockMutex(g_mtx);
    while (g_running) {
        if (g_nreq == 0) { SDL_CondWait(g_cv, g_mtx); continue; }
        art_req_t q = g_req[--g_nreq];                  /* newest first */
        SDL_UnlockMutex(g_mtx);
        art_res_t res;
        art_job(&q, &res, g_cache_dir);
        SDL_LockMutex(g_mtx);
        while (g_running && g_nres == RES_N) SDL_CondWait(g_cv, g_mtx);
        if (!g_running) { free(res.rgb); break; }
        g_res[g_nres++] = res;
        wake_ui();
    }
    SDL_UnlockMutex(g_mtx);
    return 0;
}

static int start_worker(void) {
    if (g_thread) return 0;
    if (!g_mtx && !(g_mtx = SDL_CreateMutex())) return -1;
    if (!g_cv && !(g_cv = SDL_CreateCond())) return -1;
    g_cache_dir[0] = '\0';
    if (!dev_snapshot_active()) {                      /* snapshots never write caches */
        char d[540];
        prefs_dir(d, sizeof(d));                       /* /tmp = no writable SD: RAM, so no disk cache */
        if (d[0] && strcmp(d, "/tmp") != 0) snprintf(g_cache_dir, sizeof(g_cache_dir), "%s/music-art", d);
    }
    g_running = 1;
    g_thread = SDL_CreateThreadWithStackSize(worker, "pocket-art", 256 * 1024, NULL);
    if (!g_thread) { g_running = 0; return -1; }
    return 0;
}

static slot_t *find(uint64_t key, int size) {
    for (int i = 0; i < SLOTS; ++i)
        if (g_slot[i].state != ST_FREE && g_slot[i].key == key && g_slot[i].size == size) return &g_slot[i];
    return NULL;
}

static void slot_free(slot_t *s) {
    if (s->tex) SDL_DestroyTexture(s->tex);
    memset(s, 0, sizeof(*s));
}

/* A free slot while the size class is under its share, else its least
 * recently drawn slot that is not loading; NULL when all are loading. */
static slot_t *victim(int size) {
    slot_t *free_s = NULL, *lru = NULL;
    int used = 0, cap = size == MEDIA_ART_BIG ? BIG_MAX : size == MEDIA_ART_MID ? MID_MAX : SLOTS - BIG_MAX - MID_MAX;
    for (int i = 0; i < SLOTS; ++i) {
        slot_t *s = &g_slot[i];
        if (s->state == ST_FREE) { if (!free_s) free_s = s; continue; }
        if (s->size != size) continue;
        used++;
        if (s->state != ST_PENDING && (!lru || s->stamp < lru->stamp)) lru = s;
    }
    if (free_s && used < cap) return free_s;
    return lru;
}

static SDL_Texture *make_tex(const unsigned char *rgb, int size) {
    const char *oldq = SDL_GetHint(SDL_HINT_RENDER_SCALE_QUALITY);
    char keep[8];
    snprintf(keep, sizeof(keep), "%s", oldq ? oldq : "0");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");  /* linear when fullscreen scales the 320 px art */
    SDL_Texture *t = SDL_CreateTexture(g_r, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STATIC, size, size);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, keep);
    if (t) SDL_UpdateTexture(t, NULL, rgb, size * 3);
    return t;
}

/* Collects finished jobs (render thread). */
static void pump(void) {
    if (!g_thread) return;
    art_res_t got[RES_N];
    SDL_LockMutex(g_mtx);
    int n = g_nres;
    memcpy(got, g_res, sizeof(art_res_t) * (size_t)n);
    g_nres = 0;
    if (n) SDL_CondBroadcast(g_cv);
    SDL_UnlockMutex(g_mtx);
    for (int i = 0; i < n; ++i) {
        slot_t *s = find(got[i].key, got[i].size);
        if (s && s->state == ST_PENDING) {
            if (got[i].status == ART_READY && (s->tex = make_tex(got[i].rgb, got[i].size)) != NULL) s->state = ST_READY;
            else if (got[i].status == ART_RETRY) { s->state = ST_RETRY; s->retry_at = SDL_GetTicks() + 1500; }
            else s->state = ST_NONE;
        }
        free(got[i].rgb);
    }
}

static void enqueue(const art_req_t *q) {
    SDL_LockMutex(g_mtx);
    if (g_nreq == REQ_N) {                             /* drop the oldest; it is re-requested if still shown */
        slot_t *s = find(g_req[0].key, g_req[0].size);
        if (s && s->state == ST_PENDING) memset(s, 0, sizeof(*s));
        memmove(g_req, g_req + 1, sizeof(art_req_t) * (REQ_N - 1));
        g_nreq--;
    }
    g_req[g_nreq++] = *q;
    SDL_CondSignal(g_cv);
    SDL_UnlockMutex(g_mtx);
}

static uint64_t mix_lower(uint64_t h, const char *s) {
    for (; *s; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 32);
        h = (h ^ c) * 1099511628211ull;
    }
    return h;
}

/* Album artist + album for album tracks (one decode serves the album), else artist + title. */
static uint64_t art_key(const music_track_t *t) {
    uint64_t h = 1469598103934665603ull;
    if (t->album[0]) return mix_lower(mix_lower(mix_lower(h, t->albumartist), "\x1f"), t->album);
    return mix_lower(mix_lower(mix_lower(mix_lower(h, "\x1e"), t->artist), "\x1f"), t->title);
}

/* Until this size is there: the same cover in another size (a list has just shown it), the largest first. */
static SDL_Texture *other_size(uint64_t key, int size) {
    static const int SIZES[] = {MEDIA_ART_BIG, MEDIA_ART_MID, MEDIA_ART_THUMB};
    for (int i = 0; size != MEDIA_ART_THUMB && i < 3; ++i) {
        slot_t *s = SIZES[i] == size ? NULL : find(key, SIZES[i]);
        if (s && s->state == ST_READY) { s->stamp = ++g_clock; return s->tex; }
    }
    return NULL;
}

static SDL_Texture *get(SDL_Renderer *r, const music_track_t *t, char kind, int idx, int size) {
    if (!r || !t) return NULL;
    if (g_r != r) { media_art_shutdown(); g_r = r; }
    pump();
    int gen = media_session_status()->gen;
    if (gen != g_gen) {                                /* rescan / like / queue: look again for "none" */
        for (int i = 0; i < SLOTS; ++i) if (g_slot[i].state == ST_NONE) slot_free(&g_slot[i]);
        g_gen = gen;
    }
    uint64_t key = art_key(t);
    slot_t *s = find(key, size);
    if (s && s->state == ST_RETRY && SDL_GetTicks() >= s->retry_at) { slot_free(s); s = NULL; }
    if (s) { s->stamp = ++g_clock; return s->state == ST_READY ? s->tex : s->state == ST_NONE ? NULL : other_size(key, size); }
    if (start_worker() != 0 || !(s = victim(size))) return other_size(key, size);
    slot_free(s);
    *s = (slot_t){key, size, ST_PENDING, NULL, ++g_clock, 0};
    art_req_t q = {key, size, gen, kind, idx};
    enqueue(&q);
    return other_size(key, size);
}

SDL_Texture *media_art_lib(SDL_Renderer *r, int lib_idx, int size) {
    int n = 0;
    const music_track_t *tr = media_session_tracks(&n);
    if (lib_idx < 0 || lib_idx >= n) return NULL;
    return get(r, &tr[lib_idx], 'l', lib_idx, size);
}

static const music_track_t *now_track(void) {
    const music_status_t *ms = media_session_status();
    int n = 0;
    const music_track_t *q = media_session_queue(&n);
    if (!ms->title[0] || ms->index < 0 || ms->index >= n) return NULL;
    return strcmp(q[ms->index].title, ms->title) == 0 ? &q[ms->index] : NULL;   /* else a single file (PLAYFILE) or a stale list */
}

SDL_Texture *media_art_now(SDL_Renderer *r, int size) {
    const music_track_t *t = now_track();
    return t ? get(r, t, 'q', media_session_status()->index, size) : NULL;
}

int media_art_loading(void) {
    static uint64_t song;
    static Uint32 since;
    uint64_t h = mix_lower(1469598103934665603ull, media_session_status()->title);
    if (h != song || !since) { song = h; since = SDL_GetTicks() | 1; }
    const music_track_t *t = now_track();
    slot_t *s = t ? find(art_key(t), MEDIA_ART_BIG) : NULL;
    if (s && (s->state == ST_NONE || s->state == ST_READY)) return 0;
    return SDL_GetTicks() - since < (t ? 2500u : 800u);   /* never for good: a list that does not come, a file outside it */
}

void media_art_shutdown(void) {
    if (g_thread) {
        SDL_LockMutex(g_mtx);
        g_running = 0;
        g_nreq = 0;
        SDL_CondBroadcast(g_cv);
        SDL_UnlockMutex(g_mtx);
        SDL_WaitThread(g_thread, NULL);
        g_thread = NULL;
        for (int i = 0; i < g_nres; ++i) free(g_res[i].rgb);
        g_nres = 0;
    }
    for (int i = 0; i < SLOTS; ++i) slot_free(&g_slot[i]);
    g_r = NULL;
}
