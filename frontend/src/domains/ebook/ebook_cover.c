/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Shelf data: title / author (OPF or PDF info) and the cover (EPUB cover
 * image, first comic page in natural order, first PDF page), kept whole: it
 * is fitted inside 204x306 once (ei_fit) and cached on disk (ebook_store.c,
 * .cv2) so the shelf never re-opens a book. A texture is made at the size the
 * shelf draws (eb_cover_size: Console UI 204 wide, 1:1; Modern UI smaller,
 * area-averaged once), so no cover is scaled per frame. Textures live in a
 * small LRU; at most one cached cover is read per frame, and uncached ones
 * decode on a worker thread. A card with the older cropped covers (.cov)
 * shows those at once and replaces each with the whole cover when it is in view. */
#include "domains/ebook/ebook_cover.h"
#include "domains/ebook/ebook_arc.h"
#include "domains/ebook/ebook_epub.h"
#include "domains/ebook/ebook_img.h"
#include "domains/ebook/ebook_pdf.h"
#include "domains/ebook/ebook_store.h"
#include "core/wake.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define IMG_CAP    (8u * 1024 * 1024)
#define SRC_MAX_W  1200                  /* decode covers no larger than this */
#define SRC_MAX_H  1800
#define SLOTS      16
#define COV_BYTES  (ES_COV2_W * ES_COV2_H * 3)   /* also holds an older 160x240 cover */

/* want: 1 = a decode is wanted (nothing cached, or only the older cropped cover), 2 = it is running. */
typedef struct { char path[512]; SDL_Texture *tex; unsigned stamp; int used, want; } slot_t;
static slot_t        g_slot[SLOTS];
static unsigned      g_clock;
static int           g_budget = 1;
static SDL_Renderer *g_r;
static int           g_box = ES_COV2_W;   /* width of the cover box on screen */

static int has_ext(const char *path, const char *e) {
    const char *x = strrchr(path, '.');
    return x && !strcasecmp(x, e);
}

int eb_book_meta(const char *path, char *title, size_t tcap, char *author, size_t acap) {
    if (es_meta_load(path, title, tcap, author, acap)) return 1;
    title[0] = author[0] = '\0';
    if (has_ext(path, ".pdf")) {
        if (!pf_meta(path, title, tcap, author, acap)) return 0;
    } else {
        ep_book_t b;
        if (ep_open(&b, path, 0) != 0) return 0;
        snprintf(title, tcap, "%s", b.title);
        snprintf(author, acap, "%s", b.author);
        ep_close(&b);
    }
    es_meta_save(path, title, author);
    return 1;
}

/* Decoded image bytes -> cover; 1 on success. */
static int cover_from_bytes(const unsigned char *data, size_t n, unsigned char *rgb, int *cw, int *ch) {
    int w = 0, h = 0;
    unsigned char *img = ei_decode(data, n, SRC_MAX_W, SRC_MAX_H, (long)SRC_MAX_W * SRC_MAX_H, &w, &h);
    if (!img) return 0;
    ei_fit(img, w, h, rgb, ES_COV2_W, ES_COV2_H, cw, ch);
    free(img);
    return 1;
}

static int cover_epub(const char *path, unsigned char *rgb, int *cw, int *ch) {
    ep_book_t b;
    if (ep_open(&b, path, 0) != 0) return 0;
    size_t n = 0;
    unsigned char *data = b.cover >= 0 ? (unsigned char *)ez_read(&b.zip, b.cover, IMG_CAP, &n) : NULL;
    int ok = data && cover_from_bytes(data, n, rgb, cw, ch);
    free(data);
    ep_close(&b);
    return ok;
}

static int cover_comic(const char *path, unsigned char *rgb, int *cw, int *ch) {
    ca_t a;
    if (ca_open(&a, path) != 0) return 0;
    size_t n = 0;
    unsigned char *data = ca_read(&a, 0, CA_PAGE_CAP, &n);
    int ok = data && cover_from_bytes(data, n, rgb, cw, ch);
    free(data);
    ca_close(&a);
    return ok;
}

static int cover_pdf(const char *path, unsigned char *rgb, int *cw, int *ch) {
    int w = 0, h = 0;
    unsigned char *img = pf_cover(path, ES_COV_W * 2, &w, &h);
    if (!img) return 0;
    ei_fit(img, w, h, rgb, ES_COV2_W, ES_COV2_H, cw, ch);
    free(img);
    return 1;
}

/* 1 = rgb filled; 0 = the book has no usable cover. Worker thread (no SDL). */
static int decode_cover(const char *path, unsigned char *rgb, int *cw, int *ch) {
    if (has_ext(path, ".epub")) return cover_epub(path, rgb, cw, ch);
    if (has_ext(path, ".pdf")) return cover_pdf(path, rgb, cw, ch);
    return ca_supported(path) && cover_comic(path, rgb, cw, ch);
}

/* ---- cover worker: one uncached book at a time, off the main thread ----
 * A PDF's first page can take many seconds on the device (and MuPDF's memory is
 * capped in ebook_pdf.c), so decoding never blocks a frame. A "no cover" marker
 * is cached before the decode starts: a run killed mid-decode (power, OOM) never
 * retries that book; success overwrites the marker. */
#define JOB_TIMEOUT_MS 6000u   /* a PDF cover still rendering after this is aborted */

static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_t       g_th;
static int             g_live;            /* main thread: a worker was started and not joined */
static int             g_done, g_ok;      /* guarded by g_mx */
static char            g_job[512];        /* the book being decoded (set before the start) */
static unsigned char  *g_job_rgb;
static int             g_job_w, g_job_h;  /* the cover's size (worker writes, read after g_done) */
static SDL_TimerID     g_timer;
static volatile int    g_seq;             /* job number: a late timer never stops the next job */

/* SDL timer thread: the job still running after JOB_TIMEOUT_MS is aborted (PDF renders
 * check the cookie; EPUB / comic covers are size-capped and finish on their own). */
static Uint32 timeout_cb(Uint32 ms, void *seq) {
    (void)ms;
    if ((int)(intptr_t)seq == g_seq) pf_cover_abort();
    return 0;
}

static void *cover_worker(void *arg) {
    (void)arg;
    int ok = decode_cover(g_job, g_job_rgb, &g_job_w, &g_job_h);
    es_cover2_save(g_job, ok ? g_job_rgb : NULL, g_job_w, g_job_h);
    pthread_mutex_lock(&g_mx);
    g_ok = ok;
    g_done = 1;
    pthread_mutex_unlock(&g_mx);
    wake_signal();   /* the shelf draws the new cover */
    return NULL;
}

/* Slot for path (reused if already there, else the least recently used). */
static SDL_Texture *put_slot(const char *path, SDL_Texture *t) {
    int v = -1;
    for (int i = 0; i < SLOTS && v < 0; ++i) if (g_slot[i].used && strcmp(g_slot[i].path, path) == 0) v = i;
    for (int i = 0; i < SLOTS && v < 0; ++i) if (!g_slot[i].used) v = i;
    if (v < 0) { v = 0; for (int i = 1; i < SLOTS; ++i) if (g_slot[i].stamp < g_slot[v].stamp) v = i; }
    if (g_slot[v].tex) SDL_DestroyTexture(g_slot[v].tex);
    g_slot[v].tex = t;
    g_slot[v].stamp = ++g_clock;
    g_slot[v].used = 1;
    g_slot[v].want = 0;
    snprintf(g_slot[v].path, sizeof(g_slot[v].path), "%s", path);
    return t;
}

/* w x h RGB24 as cached (box bw wide) -> a texture at the size the shelf draws. */
static SDL_Texture *texture_of(SDL_Renderer *r, const unsigned char *rgb, int w, int h, int bw) {
    int dw = w * g_box / bw, dh = h * g_box / bw;
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    unsigned char *sc = NULL;
    if (dw != w || dh != h) {
        if (!(sc = malloc((size_t)dw * (size_t)dh * 3))) return NULL;
        ei_scale_rgb(rgb, w, h, 0, 0, w, h, sc, dw, dh);
    }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STATIC, dw, dh);
    if (t) SDL_UpdateTexture(t, NULL, sc ? sc : rgb, dw * 3);
    free(sc);
    return t;
}

/* Main thread: collect a finished job. */
static void job_poll(SDL_Renderer *r) {
    if (!g_live) return;
    pthread_mutex_lock(&g_mx);
    int done = g_done, ok = g_ok;
    pthread_mutex_unlock(&g_mx);
    if (!done) return;
    pthread_join(g_th, NULL);
    if (g_timer) { SDL_RemoveTimer(g_timer); g_timer = 0; }
    g_live = 0;
    if (ok) put_slot(g_job, texture_of(r, g_job_rgb, g_job_w, g_job_h, ES_COV2_W));
    else for (int i = 0; i < SLOTS; ++i)   /* no cover: an older one on show stays */
        if (g_slot[i].used && strcmp(g_slot[i].path, g_job) == 0) g_slot[i].want = 0;
    free(g_job_rgb);
    g_job_rgb = NULL;
}

static void job_start(const char *path) {
    if (!(g_job_rgb = malloc(COV_BYTES))) return;
    snprintf(g_job, sizeof(g_job), "%s", path);
    es_cover2_save(g_job, NULL, 0, 0);   /* the marker first (see above) */
    g_done = g_ok = 0;
    ++g_seq;
    if (pthread_create(&g_th, NULL, cover_worker, NULL) == 0) {
        g_live = 1;
        g_timer = SDL_AddTimer(JOB_TIMEOUT_MS, timeout_cb, (void *)(intptr_t)g_seq);
        return;
    }
    free(g_job_rgb);   /* no thread: the slot keeps what it shows, never retried this run */
    g_job_rgb = NULL;
    for (int i = 0; i < SLOTS; ++i) if (g_slot[i].used && strcmp(g_slot[i].path, path) == 0) g_slot[i].want = 0;
}

void eb_cover_begin_frame(void) { g_budget = 1; }

void eb_cover_size(int box_w) {
    if (box_w < 16 || box_w > ES_COV2_W) box_w = ES_COV2_W;
    if (box_w == g_box) return;
    g_box = box_w;
    for (int i = 0; i < SLOTS; ++i) {   /* made for the other size: load again */
        if (g_slot[i].tex) SDL_DestroyTexture(g_slot[i].tex);
        memset(&g_slot[i], 0, sizeof(g_slot[i]));
    }
}

void eb_cover_flush(void) {
    for (int i = 0; i < SLOTS; ++i) {
        if (g_slot[i].tex) SDL_DestroyTexture(g_slot[i].tex);
        memset(&g_slot[i], 0, sizeof(g_slot[i]));
    }
    g_r = NULL;
}

/* Cached covers load here (one small file read per frame at most); an uncached one
 * goes to the worker, one at a time, and its slot fills when it is done (NULL
 * meanwhile). Cached covers keep loading while the worker is busy. */
SDL_Texture *eb_cover_get(SDL_Renderer *r, const char *path) {
    if (!path || !path[0]) return NULL;
    if (g_r != r) { eb_cover_flush(); g_r = r; }
    job_poll(r);
    for (int i = 0; i < SLOTS; ++i) {
        slot_t *s = &g_slot[i];
        if (!s->used || strcmp(s->path, path) != 0) continue;
        s->stamp = ++g_clock;
        if (s->want == 1 && !g_live) { s->want = 2; job_start(path); }   /* the worker's wake brings the next frame */
        return s->tex;
    }
    if (g_budget <= 0) { wake_signal(); return NULL; }   /* next frame: ask for one, even with no input */
    --g_budget;
    unsigned char *rgb = malloc(COV_BYTES);
    if (!rgb) return NULL;
    int w = 0, h = 0, c = es_cover2_load(path, rgb, &w, &h);
    SDL_Texture *t = NULL;
    if (c > 0) t = put_slot(path, texture_of(r, rgb, w, h, ES_COV2_W));
    else {   /* no whole cover yet: the older cropped one shows meanwhile, or decides "no cover" */
        int old = es_cover_load(path, rgb);
        t = put_slot(path, old > 0 ? texture_of(r, rgb, ES_COV_W, ES_COV_H, ES_COV_W) : NULL);
        if (c < 0 && old != 0) {
            for (int i = 0; i < SLOTS; ++i) if (g_slot[i].used && strcmp(g_slot[i].path, path) == 0) g_slot[i].want = 1;
            wake_signal();   /* the next frame starts its decode when the worker is free */
        }
    }
    free(rgb);
    return t;
}

/* 1 = settled: the texture, or none, is final (0 while its decode is wanted or running). */
int eb_cover_known(const char *path) {
    for (int i = 0; i < SLOTS; ++i)
        if (g_slot[i].used && strcmp(g_slot[i].path, path) == 0) return g_slot[i].tex || !g_slot[i].want;
    return 0;
}

/* Home's continue card: the book's real cover (recents_set_art). Home never
 * calls eb_cover_begin_frame, so this grants its own one-decode budget; the
 * result is cached in the slots, so later frames are a lookup. */
SDL_Texture *eb_recent_art(SDL_Renderer *r, const recent_item_t *it) {
    if (!it || !it->path[0]) return NULL;
    if (!eb_cover_known(it->path)) eb_cover_begin_frame();
    return eb_cover_get(r, it->path);
}
