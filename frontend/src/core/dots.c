/* SPDX-License-Identifier: AGPL-3.0-only */
/* Letters, pictures and meters made of round dots: made once, kept as textures (core/dots.h). */
#include "core/dots.h"
#include "core/dots_priv.h"
#include "core/draw.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEEP 192

typedef struct { char key[64]; SDL_Texture *t; int w, h; Uint32 used; } ent_t;
static ent_t         g_ent[KEEP];
static SDL_Renderer *g_r;
static Uint32        g_tick;
static uint32_t     *g_px;   /* the one being made */
static int           g_w, g_h;

void dots_shutdown(void) {
    for (int i = 0; i < KEEP; ++i) if (g_ent[i].t) SDL_DestroyTexture(g_ent[i].t);
    memset(g_ent, 0, sizeof(g_ent));
    g_r = NULL;
}

static ent_t *find(SDL_Renderer *r, const char *key) {
    if (g_r != r) { memset(g_ent, 0, sizeof(g_ent)); g_r = r; }   /* its textures went with the old one */
    for (int i = 0; i < KEEP; ++i) if (g_ent[i].t && strcmp(g_ent[i].key, key) == 0) { g_ent[i].used = ++g_tick; return &g_ent[i]; }
    return NULL;
}

int dots_have(SDL_Renderer *r, const char *key) { return find(r, key) != NULL; }

int dots_open(int w, int h) {
    free(g_px);
    g_w = w < 1 ? 1 : w; g_h = h < 1 ? 1 : h;
    g_px = calloc((size_t)g_w * (size_t)g_h, 4);
    return g_px != NULL;
}

static void cover(int x, int y, float a) {
    uint32_t *p = &g_px[(size_t)y * (size_t)g_w + (size_t)x], v = (uint32_t)(a * 255.0f + 0.5f);
    if (v > *p >> 24) *p = v << 24 | 0xFFFFFFu;
}

void dots_put(float cx, float cy, float d) {
    if (!g_px) return;
    float rad = d / 2;
    int x0 = (int)floorf(cx - rad - 1), x1 = (int)ceilf(cx + rad + 1), y0 = (int)floorf(cy - rad - 1), y1 = (int)ceilf(cy + rad + 1);
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < g_h; ++y)
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < g_w; ++x) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, a = rad + 0.5f - sqrtf(dx * dx + dy * dy);
            if (a > 0) cover(x, y, a > 1 ? 1 : a);
        }
}

void dots_close(SDL_Renderer *r, const char *key) {
    if (!g_px) return;
    ent_t *e = &g_ent[0];
    for (int i = 1; i < KEEP; ++i) if (g_ent[i].used < e->used) e = &g_ent[i];
    if (e->t) SDL_DestroyTexture(e->t);
    e->t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, g_w, g_h);
    if (e->t) {
        SDL_UpdateTexture(e->t, NULL, g_px, g_w * 4);
        SDL_SetTextureBlendMode(e->t, SDL_BLENDMODE_BLEND);
        snprintf(e->key, sizeof(e->key), "%s", key);
        e->w = g_w; e->h = g_h; e->used = ++g_tick;
    }
    free(g_px);
    g_px = NULL;
}

void dots_show(SDL_Renderer *r, const char *key, int x, int y, SDL_Color c) {
    ent_t *e = find(r, key);
    if (!e) return;
    SDL_SetTextureColorMod(e->t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(e->t, c.a);
    SDL_Rect q = {x, y, e->w, e->h};
    SDL_RenderCopy(r, e->t, NULL, &q);
}

/* ---- letters ---- */

static const char *glyph(char c) {
    for (const dots_glyph_t *g = DOTS_FACE; g->c; ++g) if (g->c == c) return g->rows;
    return NULL;
}

/* Rows apart by a space; puts their dots when d > 0. Returns the widest row. */
static int rows(const char *s, float x, float y, float p, float d) {
    int w = 0, i = 0, j = 0;
    for (; *s; ++s) {
        if (*s == ' ') { ++j; i = 0; continue; }
        if (*s == '#' && d > 0) dots_put(x + ((float)i + 0.5f) * p, y + ((float)j + 0.5f) * p, d);
        if (*s != '-') ++i;
        if (i > w) w = i;
    }
    return w;
}

static int cells(const char *s) {
    int n = 0;
    for (; *s; ++s) { const char *g = glyph(*s); n += (g ? rows(g, 0, 0, 1, 0) : 3) + 1; }
    return n > 0 ? n - 1 : 0;
}

static int from(int x, int w, int al) { return al == DOTS_CENTER ? x - w / 2 : al == DOTS_RIGHT ? x - w : x; }

int dots_text_w(const char *s, float p) { return (int)ceilf((float)cells(s) * p); }

void dots_text(SDL_Renderer *r, const char *s, int x, int y, float p, SDL_Color c, int al) {
    char key[64];
    int w = dots_text_w(s, p);
    snprintf(key, sizeof(key), "t%.2f %.52s", (double)p, s);
    if (!dots_have(r, key) && dots_open(w + 1, (int)ceilf(12 * p) + 1)) {
        float at = 0;
        for (const char *q = s; *q; ++q) {
            const char *g = glyph(*q);
            at += (float)((g ? rows(g, at, 0, p, p * 0.94f) : 3) + 1) * p;
        }
        dots_close(r, key);
    }
    dots_show(r, key, from(x, w, al), y, c);
}

/* Which dots a text has: one bit per row in each column. */
static void columns(const char *s, unsigned short *col, int max) {
    int at = 0;
    memset(col, 0, (size_t)max * sizeof(*col));
    for (; *s; ++s) {
        const char *g = glyph(*s);
        int i = 0, j = 0, w = 0;
        for (const char *q = g ? g : ""; *q; ++q) {
            if (*q == ' ') { ++j; i = 0; continue; }
            if (*q == '#' && at + i < max && j < 16) col[at + i] |= (unsigned short)(1u << j);
            if (*q != '-' && ++i > w) w = i;
        }
        at += (g ? w : 3) + 1;
    }
}

void dots_change(SDL_Renderer *r, const char *was, const char *s, int x, int y, float p, SDL_Color c, int al, float t) {
    enum { MAX = 48 };
    unsigned short a[MAX], b[MAX];
    char key[64];
    int w = dots_text_w(s, p);
    float u = 2 * t, v = (t - 0.35f) / 0.65f, out = u >= 1 ? 0 : (1 - u) * (1 - u) * (1 - u), in = v <= 0 ? 0 : 1 - (1 - v) * (1 - v) * (1 - v);
    columns(was, a, MAX);
    columns(s, b, MAX);
    x = from(x, w, al);
    snprintf(key, sizeof(key), "x%.2f %.24s>%.24s", (double)p, was, s);
    if (!dots_have(r, key) && dots_open(w + 1, (int)ceilf(12 * p) + 1)) {
        for (int i = 0; i < MAX; ++i) for (int j = 0; j < 16; ++j) if (a[i] & b[i] & 1u << j) dots_put(((float)i + 0.5f) * p, ((float)j + 0.5f) * p, p * 0.94f);
        dots_close(r, key);
    }
    dots_show(r, key, x, y, c);
    for (int i = 0; i < MAX; ++i)
        for (int j = 0; j < 16; ++j) {
            int o = a[i] >> j & 1, n = b[i] >> j & 1, d = (int)(p * 0.94f * (n ? in : out) + 0.5f);
            if (o != n && d > 0) draw_disc(r, x + (int)(((float)i + 0.5f) * p + 0.5f), y + (int)(((float)j + 0.5f) * p + 0.5f), d, c);
        }
}

int dots_caps_w(const char *s, float p) { int n = (int)strlen(s); return n ? (int)ceilf((float)(6 * n - 1) * p) : 0; }

void dots_caps(SDL_Renderer *r, const char *s, int x, int y, float p, SDL_Color c, int al) {
    char key[64];
    int w = dots_caps_w(s, p);
    snprintf(key, sizeof(key), "c%.2f %.52s", (double)p, s);
    if (!dots_have(r, key) && dots_open(w + 1, (int)ceilf(7 * p) + 1)) {
        for (int n = 0; s[n]; ++n) {
            int k = s[n] >= 'A' && s[n] <= 'Z' ? s[n] - 'A' : s[n] >= 'a' && s[n] <= 'z' ? s[n] - 'a' : s[n] >= '0' && s[n] <= '9' ? 26 + s[n] - '0' : -1;
            for (int j = 0; k >= 0 && j < 7; ++j)
                for (int i = 0; i < 5; ++i)
                    if (DOTS_CAPS[k][j] >> (4 - i) & 1) dots_put(((float)(6 * n + i) + 0.5f) * p, ((float)j + 0.5f) * p, p * 0.94f);
        }
        dots_close(r, key);
    }
    dots_show(r, key, from(x, w, al), y, c);
}

void dots_pic(SDL_Renderer *r, const char *name, int x, int cy, float p, SDL_Color c, int al) {
    const char *s = NULL;
    for (const dots_pic_t *d = DOTS_PICS; d->name && !s; ++d) if (strcmp(d->name, name) == 0) s = d->rows;
    if (!s) return;
    int n = 1;
    for (const char *q = s; *q; ++q) n += *q == ' ';
    int w = (int)ceilf((float)rows(s, 0, 0, 1, 0) * p), h = (int)ceilf((float)n * p);
    char key[64];
    snprintf(key, sizeof(key), "p%.2f %.52s", (double)p, name);
    if (!dots_have(r, key) && dots_open(w + 1, h + 1)) { rows(s, 0, 0, p, p * 0.94f); dots_close(r, key); }
    dots_show(r, key, from(x, w, al), cy - h / 2, c);
}

void dots_pic_rows(SDL_Renderer *r, const char *name, int cx, int cy, float p, SDL_Color c, const float *size, int n) {
    const char *s = NULL;
    for (const dots_pic_t *d = DOTS_PICS; d->name && !s; ++d) if (strcmp(d->name, name) == 0) s = d->rows;
    if (!s) return;
    int x = cx - (int)ceilf((float)rows(s, 0, 0, 1, 0) * p) / 2, y = cy - (int)ceilf((float)n * p) / 2, i = 0, j = 0;
    for (; *s && j < n; ++s, ++i) {
        if (*s == ' ') { ++j; i = -1; continue; }
        int d = (int)(p * 0.94f * size[j] + 0.5f);
        if (*s == '#' && d > 0) draw_disc(r, x + (int)(((float)i + 0.5f) * p + 0.5f), y + (int)(((float)j + 0.5f) * p + 0.5f), d, c);
    }
}

static void part(SDL_Renderer *r, int x, int y, int cols, int all, int a, int b, float p, float size, SDL_Color c) {
    if (a >= b) return;
    char key[64];
    snprintf(key, sizeof(key), "f%.2f %.2f %d %d %d %d", (double)p, (double)size, cols, all, a, b);
    if (!dots_have(r, key) && dots_open((int)ceilf((float)cols * p) + 1, (int)ceilf((float)((all + cols - 1) / cols) * p) + 1)) {
        for (int k = a; k < b; ++k) dots_put(((float)(k % cols) + 0.5f) * p, ((float)(k / cols) + 0.5f) * p, p * size);
        dots_close(r, key);
    }
    dots_show(r, key, x, y, c);
}

void dots_field(SDL_Renderer *r, int x, int y, int cols, int nrows, int n, float p, float size, SDL_Color on, SDL_Color off) {
    int all = cols * nrows;
    if (n < 0) n = 0;
    if (n > all) n = all;
    part(r, x, y, cols, all, n, all, p, size, off);
    part(r, x, y, cols, all, 0, n, p, size, on);
}

void dots_level(SDL_Renderer *r, int x, int y, int cols, int nrows, int n, float p, float size, SDL_Color on, SDL_Color off) {
    int all = cols * nrows;
    n = n < 0 ? 0 : n > all ? all : n;
    part(r, x, y, cols, all, n, all, p, size, off);
    if (n > 1) part(r, x, y, cols, all, 0, n - 1, p, size, on);
    if (n > 0) part(r, x, y, cols, all, n - 1, n, p, size, DOTS_LIVE);
}

/* s with the n letters from `at` in orange. */
static void sparked(SDL_Renderer *r, const char *s, int at, int n, int x, int y, float p, SDL_Color c) {
    char t[32], mid[8];
    int w = dots_text_w(s, p);
    snprintf(t, sizeof(t), "%.*s", at, s);
    dots_text(r, t, x, y, p, c, DOTS_LEFT);
    snprintf(t, sizeof(t), "%.*s", at + n, s);
    snprintf(mid, sizeof(mid), "%.*s", n, s + at);
    dots_text(r, mid, x + dots_text_w(t, p) - dots_text_w(mid, p), y, p, DOTS_LIVE, DOTS_LEFT);
    if (s[at + n]) dots_text(r, s + at + n, x + w - dots_text_w(s + at + n, p), y, p, c, DOTS_LEFT);
}

void dots_time(SDL_Renderer *r, const char *s, int x, int y, float p, SDL_Color c, int al) {
    const char *colon = strchr(s, ':');
    if (!colon || colon == s) { dots_text(r, s, x, y, p, c, al); return; }
    sparked(r, s, (int)(colon - s), 1, al == DOTS_LEFT ? x : x - dots_text_w(s, p) / (al == DOTS_CENTER ? 2 : 1), y, p, c);
}

void dots_brand(SDL_Renderer *r, int x, int y, float p, SDL_Color c) { sparked(r, "PocketOS", 6, 2, x, y, p, c); }

/* ---- edges ---- */

void dots_round(SDL_Renderer *r, SDL_Rect q, int rad, SDL_Color c) {
    char key[64];
    for (int k = 0; k < 4; ++k) {
        snprintf(key, sizeof(key), "r%d %d", rad, k);
        if (!dots_have(r, key) && dots_open(rad, rad)) {
            float ox = k & 1 ? 0.0f : (float)rad, oy = k & 2 ? 0.0f : (float)rad;
            for (int y = 0; y < rad; ++y)
                for (int x = 0; x < rad; ++x) {
                    float dx = (float)x + 0.5f - ox, dy = (float)y + 0.5f - oy, a = sqrtf(dx * dx + dy * dy) - (float)rad + 0.5f;
                    if (a > 0) cover(x, y, a > 1 ? 1 : a);
                }
            dots_close(r, key);
        }
        dots_show(r, key, k & 1 ? q.x + q.w - rad : q.x, k & 2 ? q.y + q.h - rad : q.y, c);
    }
}

void dots_line(SDL_Renderer *r, int x, int y, int w, SDL_Color c) {
    char key[64];
    snprintf(key, sizeof(key), "l%d", w);
    if (!dots_have(r, key) && dots_open(w, 4)) {
        for (float at = 2; at < (float)w - 1; at += 7) dots_put(at, 2, 2.4f);
        dots_close(r, key);
    }
    dots_show(r, key, x, y - 2, c);
}
