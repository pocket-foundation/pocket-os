/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_cover_job.h"
#include "domains/games/games_cover.h"
#include "core/fun.h"
#include "core/wake.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stb_image.h"

/* Box-filter scale of RGBA src (w x h) to dw x dh ARGB at px (rows of `stride`). */
static void scale_to(uint32_t *px, int stride, int dw, int dh, const unsigned char *src, int w, int h) {
    for (int dy = 0; dy < dh; ++dy) {
        int sy0 = (int)((long)dy * h / dh), sy1 = (int)((long)(dy + 1) * h / dh);
        if (sy1 <= sy0) sy1 = sy0 + 1;
        for (int dx = 0; dx < dw; ++dx) {
            int sx0 = (int)((long)dx * w / dw), sx1 = (int)((long)(dx + 1) * w / dw);
            if (sx1 <= sx0) sx1 = sx0 + 1;
            unsigned long rs = 0, gs = 0, bs = 0, as = 0, n = 0;
            for (int y = sy0; y < sy1 && y < h; ++y)
                for (int x = sx0; x < sx1 && x < w; ++x) {
                    const unsigned char *p = src + ((size_t)y * w + x) * 4;
                    rs += p[0]; gs += p[1]; bs += p[2]; as += p[3]; ++n;
                }
            if (!n) continue;
            px[(size_t)dy * stride + dx] =
                ((uint32_t)(as / n) << 24) | ((uint32_t)(rs / n) << 16) | ((uint32_t)(gs / n) << 8) | (uint32_t)(bs / n);
        }
    }
}

/* Same for a picture smaller than its box: linear, no blocks. */
static void enlarge_to(uint32_t *px, int dw, int dh, const unsigned char *src, int w, int h) {
    for (int y = 0; y < dh; ++y) {
        float v = (y + 0.5f) * h / dh - 0.5f;
        if (v < 0) v = 0;
        int y0 = (int)v, y1 = y0 + 1 < h ? y0 + 1 : y0;
        for (int x = 0; x < dw; ++x) {
            float u = (x + 0.5f) * w / dw - 0.5f;
            if (u < 0) u = 0;
            int x0 = (int)u, x1 = x0 + 1 < w ? x0 + 1 : x0;
            const unsigned char *a = src + ((size_t)y0 * w + x0) * 4, *b = src + ((size_t)y0 * w + x1) * 4;
            const unsigned char *c = src + ((size_t)y1 * w + x0) * 4, *d = src + ((size_t)y1 * w + x1) * 4;
            uint32_t o[4];
            for (int k = 0; k < 4; ++k) {
                float t = a[k] + (b[k] - a[k]) * (u - x0), q = c[k] + (d[k] - c[k]) * (u - x0);
                o[k] = (uint32_t)(t + (q - t) * (v - y0) + 0.5f);
            }
            px[(size_t)y * dw + x] = o[3] << 24 | o[0] << 16 | o[1] << 8 | o[2];
        }
    }
}

/* Every pixel votes for the family of its hue, the colourful ones louder. */
static int family(const uint32_t *px, const SDL_Rect *b) {
    long v[FAM_COUNT] = {0};
    for (int y = b->y; y < b->y + b->h; y += 2)
        for (int x = b->x; x < b->x + b->w; x += 2) {
            uint32_t p = px[y * COVER_W + x];
            if (p >> 24 < 128) continue;
            int cr = p >> 16 & 255, cg = p >> 8 & 255, cb = p & 255;
            int hi = cr > cg ? cr : cg, lo = cr < cg ? cr : cg;
            if (cb > hi) hi = cb;
            if (cb < lo) lo = cb;
            int d = hi - lo;
            if (d < 28) { v[FAM_GREY] += 22; continue; }
            int hue = hi == cr ? 60 * (cg - cb) / d : hi == cg ? 120 + 60 * (cb - cr) / d : 240 + 60 * (cr - cg) / d;
            if (hue < 0) hue += 360;
            v[hue < 22 || hue >= 300 ? FAM_RED : hue < 68 ? FAM_YELLOW : hue < 172 ? FAM_GREEN : FAM_BLUE] += d;
        }
    int best = FAM_GREY;
    for (int i = 0; i < FAM_COUNT; ++i) if (v[i] > v[best]) best = i;
    return best;
}

static unsigned char *load_one(const char *path, int *w, int *h) {
    int comp = 0;
    if (!stbi_info(path, w, h, &comp) || *w < 1 || *h < 1 || *w > 4096 || *h > 4096) return NULL;
    return stbi_load(path, w, h, &comp, 4);
}

/* RGBA pixels of a picture of a sane size, or of the one named after it, else NULL. */
static unsigned char *load(const char *path, int *w, int *h) {
    const char *nl = strchr(path, '\n');
    if (!nl) return load_one(path, w, h);
    char p[640];
    snprintf(p, sizeof(p), "%.*s", (int)(nl - path), path);
    unsigned char *img = load_one(p, w, h);
    char *sl = img ? NULL : strrchr(p, '/');
    if (!sl) return img;
    snprintf(sl + 1, sizeof(p) - (size_t)(sl + 1 - p), "%s", nl + 1);
    return load_one(p, w, h);
}

/* Fitted whole ("contain") into COVER_W x COVER_H. */
void cover_job_decode(const char *path, cover_art_t *o) {
    int w = 0, h = 0;
    *o = (cover_art_t){NULL, {0, 0, COVER_W, COVER_H}, 0, 0, FAM_GREY};
    unsigned char *img = load(path, &w, &h);
    if (!img) return;
    o->px = calloc((size_t)COVER_W * COVER_H, sizeof(uint32_t));
    if (o->px) {
        float sc = (float)COVER_W / (float)w;
        if ((float)COVER_H / (float)h < sc) sc = (float)COVER_H / (float)h;
        int dw = (int)(w * sc + 0.5f), dh = (int)(h * sc + 0.5f);
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
        if (dw > COVER_W) dw = COVER_W;
        if (dh > COVER_H) dh = COVER_H;
        o->src = (SDL_Rect){(COVER_W - dw) / 2, (COVER_H - dh) / 2, dw, dh};
        o->iw = w; o->ih = h;
        scale_to(o->px + (size_t)o->src.y * COVER_W + o->src.x, COVER_W, dw, dh, img, w, h);
        o->fam = family(o->px, &o->src);
    }
    stbi_image_free(img);
}

void cover_job_fit(int iw, int ih, int bw, int bh, int *w, int *h) {
    float sc = (float)bw / iw;
    if ((float)bh / ih < sc) sc = (float)bh / ih;
    *w = (int)(iw * sc + 0.5f); *h = (int)(ih * sc + 0.5f);
    if (*w > bw) *w = bw;
    if (*h > bh) *h = bh;
    if (*w < 1) *w = 1;
    if (*h < 1) *h = 1;
}

/* Scaled to dw x dh; frees img. */
static uint32_t *sharp(unsigned char *img, int w, int h, int dw, int dh) {
    if (!img) return NULL;
    uint32_t *px = calloc((size_t)dw * (size_t)dh, sizeof(uint32_t));
    if (px && w < dw) enlarge_to(px, dw, dh, img, w, h);
    else if (px) scale_to(px, dw, dw, dh, img, w, h);
    stbi_image_free(img);
    return px;
}

uint32_t *cover_job_sharp_decode(const char *path, int dw, int dh) {
    int w = 0, h = 0;
    unsigned char *img = load(path, &w, &h);
    return sharp(img, w, h, dw, dh);
}

uint32_t *cover_job_fit_decode(const char *path, int *dw, int *dh) {
    int w = 0, h = 0;
    unsigned char *img = load(path, &w, &h);
    if (img) cover_job_fit(w, h, *dw, *dh, dw, dh);
    return sharp(img, w, h, *dw, *dh);
}

typedef struct { unsigned serial, seq; int want; char path[640]; } job_t;
typedef struct { int slot; unsigned serial; cover_art_t a; } res_t;
enum { S_NONE = 0, S_WANT, S_RUN, S_DONE };

static SDL_mutex  *g_mx;
static SDL_cond   *g_cv;
static SDL_Thread *g_thr;
static job_t       g_job[COVER_JOB_SLOTS];
static res_t       g_res[COVER_JOB_SLOTS];
static int         g_nres;
static unsigned    g_seq;
static struct { int st, fit; unsigned serial; int w, h; char path[640]; uint32_t *px; } g_sharp;   /* the focused game's */
static unsigned    g_gen;   /* cover_job_cancel_all() count: older decodes are dropped */

/* Locked on entry and exit. */
static void do_sharp(void) {
    char path[sizeof(g_sharp.path)];
    unsigned serial = g_sharp.serial;
    int w = g_sharp.w, h = g_sharp.h, fit = g_sharp.fit;
    memcpy(path, g_sharp.path, sizeof(path));
    g_sharp.st = S_RUN;
    SDL_UnlockMutex(g_mx);
    uint32_t *px = fit ? cover_job_fit_decode(path, &w, &h) : cover_job_sharp_decode(path, w, h);
    SDL_LockMutex(g_mx);
    if (g_sharp.st != S_RUN || g_sharp.serial != serial) { free(px); return; }   /* cancelled, or another game's by now */
    g_sharp.st = S_DONE;
    g_sharp.w = w; g_sharp.h = h;
    g_sharp.px = px;
    wake_signal();
}

static int worker(void *arg) {
    (void)arg;
    SDL_LockMutex(g_mx);
    for (;;) {
        int pick = -1;
        for (int i = 0; i < COVER_JOB_SLOTS; ++i)   /* newest request first: the rows on screen now */
            if (g_job[i].want && (pick < 0 || g_job[i].seq > g_job[pick].seq)) pick = i;
        if (g_sharp.st == S_WANT && (pick < 0 || g_sharp.fit)) { do_sharp(); continue; }   /* a port's screenshot comes before the wall */
        if (pick < 0 || g_nres == COVER_JOB_SLOTS) { SDL_CondWait(g_cv, g_mx); continue; }
        job_t j = g_job[pick];
        unsigned gen = g_gen;
        g_job[pick].want = 0;
        SDL_UnlockMutex(g_mx);
        res_t r = {pick, j.serial, {0}};
        cover_job_decode(j.path, &r.a);
        SDL_LockMutex(g_mx);
        if (gen != g_gen || (g_job[pick].want && g_job[pick].serial != j.serial)) { free(r.a.px); continue; }   /* cancelled / slot reused */
        g_res[g_nres++] = r;
        wake_signal();   /* the wall redraws with the cover */
    }
    return 0;
}

static int start(void) {
    if (!g_mx) {
        g_mx = SDL_CreateMutex();
        g_cv = SDL_CreateCond();
        if (!g_mx || !g_cv) return -1;
        g_thr = SDL_CreateThreadWithStackSize(worker, "pocket-cover", 256 * 1024, NULL);
        if (g_thr) SDL_DetachThread(g_thr);
    }
    return g_thr ? 0 : -1;
}

int cover_job_post(int slot, unsigned serial, const char *path) {
    if (slot < 0 || slot >= COVER_JOB_SLOTS || !path || start() != 0) return -1;
    SDL_LockMutex(g_mx);
    job_t *j = &g_job[slot];
    j->serial = serial;
    j->seq = ++g_seq;
    j->want = 1;
    snprintf(j->path, sizeof(j->path), "%s", path);
    SDL_CondSignal(g_cv);
    SDL_UnlockMutex(g_mx);
    return 0;
}

void cover_job_cancel_all(void) {
    if (!g_mx) return;
    SDL_LockMutex(g_mx);
    ++g_gen;
    for (int i = 0; i < COVER_JOB_SLOTS; ++i) g_job[i].want = 0;
    while (g_nres > 0) free(g_res[--g_nres].a.px);
    free(g_sharp.px);
    g_sharp.px = NULL;
    g_sharp.st = S_NONE;
    SDL_UnlockMutex(g_mx);
}

int cover_job_take(int *slot, unsigned *serial, cover_art_t *out) {
    if (!g_mx) return 0;
    SDL_LockMutex(g_mx);
    int got = g_nres > 0;
    if (got) {
        res_t r = g_res[--g_nres];
        *slot = r.slot; *serial = r.serial; *out = r.a;
        SDL_CondSignal(g_cv);   /* a full result list held the worker */
    }
    SDL_UnlockMutex(g_mx);
    return got;
}

static int post(unsigned serial, const char *path, int w, int h, int fit) {
    if (!path || w < 1 || h < 1 || start() != 0) return -1;
    SDL_LockMutex(g_mx);
    free(g_sharp.px);
    g_sharp.px = NULL;
    g_sharp.st = S_WANT;
    g_sharp.serial = serial; g_sharp.fit = fit; g_sharp.w = w; g_sharp.h = h;
    snprintf(g_sharp.path, sizeof(g_sharp.path), "%s", path);
    SDL_CondSignal(g_cv);
    SDL_UnlockMutex(g_mx);
    return 0;
}

int cover_job_sharp_post(unsigned serial, const char *path, int w, int h) { return post(serial, path, w, h, 0); }
int cover_job_fit_post(unsigned serial, const char *path, int w, int h) { return post(serial, path, w, h, 1); }

int cover_job_sharp_take(unsigned *serial, int *w, int *h, uint32_t **px) {
    if (!g_mx) return 0;
    SDL_LockMutex(g_mx);
    int got = g_sharp.st == S_DONE;
    if (got) { *serial = g_sharp.serial; *w = g_sharp.w; *h = g_sharp.h; *px = g_sharp.px; g_sharp.px = NULL; g_sharp.st = S_NONE; }
    SDL_UnlockMutex(g_mx);
    return got;
}

int cover_job_sharp_busy(void) {
    if (!g_mx) return 0;
    SDL_LockMutex(g_mx);
    int busy = g_sharp.st != S_NONE;
    SDL_UnlockMutex(g_mx);
    return busy;
}
