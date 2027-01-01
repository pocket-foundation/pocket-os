/* SPDX-License-Identifier: AGPL-3.0-only */
/* The field of dots and the name in it (scene.h). */
#include "scene.h"
#include "anim.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define P        14           /* the pitch: one cell */
#define NAME_H   9            /* dots */
#define LEVELS   16           /* steps of brightness of a field dot: a cell is drawn again only for a new step */
#define UNSEEN   0xFFFFFFFFu  /* this cell was never drawn: the old picture is still there */
#define WAVE_W   70.0         /* half the width of a wave, px */

/* The letters of the name, from frontend/src/core/dots_face.c. */
static const char *const LETTER[8] = {
    "#####. #....# #....# #....# #####. #..... #..... #..... #.....",   /* P */
    "- - - .###. #...# #...# #...# #...# .###.",                        /* o */
    "- - - .###. #...# #.... #.... #...# .###.",                        /* c */
    "#.... #.... #.... #..#. #.#.. ##... #.#.. #..#. #...#",            /* k */
    "- - - .###. #...# ##### #.... #...# .###.",                        /* e */
    "- .#.. .#.. #### .#.. .#.. .#.. .#.. ..##",                        /* t */
    ".####. #....# #....# #....# #....# #....# #....# #....# .####.",   /* O */
    ".####. #....# #..... #..... .####. .....# .....# #....# .####.",   /* S */
};

typedef struct { float r; int8_t letter, row; int16_t col; } cell_t;   /* letter < 0: the field */
static cell_t   *g_cell;
static uint32_t *g_key;         /* what is on the screen in each cell */
static int       g_nc, g_nr, g_x0, g_y0, g_sweep;

static inline uint32_t pack(const canvas_t *c, uint32_t rgb) {
    uint32_t p = (((rgb >> 16) & 0xFF) << c->ro) | (((rgb >> 8) & 0xFF) << c->go) | ((rgb & 0xFF) << c->bo);
    return c->to >= 0 ? p | 0xFFu << c->to : p;
}

static int letter_w(const char *s) {
    int w = 0, n = 0;
    for (;; ++s) {
        if (*s == '#' || *s == '.') { if (++n > w) w = n; }
        else n = 0;
        if (!*s) return w;
    }
}

static int grid(const canvas_t *c) {
    int cols = -1;
    for (int l = 0; l < 8; ++l) cols += letter_w(LETTER[l]) + 1;
    int nx = (c->w - cols * P) / 2, ny = (c->h - NAME_H * P) / 2;   /* the name, its top left */
    int ci = (nx + P - 1) / P, ri = (ny + P - 1) / P;               /* and its first cell */
    g_x0 = nx - ci * P;
    g_y0 = ny - ri * P;
    g_nc = (c->w - g_x0 + P - 1) / P;
    g_nr = (c->h - g_y0 + P - 1) / P;
    size_t n = (size_t)g_nc * (size_t)g_nr;
    g_cell = calloc(n, sizeof(*g_cell));
    g_key = malloc(n * sizeof(*g_key));
    if (!g_cell || !g_key) return -1;
    memset(g_key, 0xFF, n * sizeof(*g_key));
    for (int j = 0; j < g_nr; ++j)
        for (int i = 0; i < g_nc; ++i) {
            cell_t *q = &g_cell[j * g_nc + i];
            q->r = (float)hypot(g_x0 + (i + .5) * P - c->w / 2.0, g_y0 + (j + .5) * P - c->h / 2.0);
            q->letter = -1;
        }
    for (int l = 0, at = 0; l < 8; at += letter_w(LETTER[l]) + 1, ++l) {
        int i = 0, j = 0;
        for (const char *s = LETTER[l]; *s; ++s) {
            if (*s == ' ') { ++j; i = 0; continue; }
            if (*s == '#' && ri + j < g_nr && ci + at + i < g_nc) {
                cell_t *q = &g_cell[(ri + j) * g_nc + ci + at + i];
                q->letter = (int8_t)l;
                q->row = (int8_t)j;
                q->col = (int16_t)(at + i);
            }
            ++i;
        }
    }
    return 0;
}

/* One cell ready to copy: a dot of diameter d on black, its edge one pixel soft. */
static void dot(const canvas_t *c, uint32_t *px, double d, uint32_t col) {
    for (int b = 0; b < P; ++b)
        for (int a = 0; a < P; ++a) {
            double dx = a + .5 - P / 2.0, dy = b + .5 - P / 2.0;
            px[b * P + a] = pack(c, mix_rgb(C_BLACK, col, d <= 0 ? 0 : d / 2 + .5 - sqrt(dx * dx + dy * dy)));
        }
}

static int put(canvas_t *c, int k, const uint32_t *px) {
    int x = g_x0 + k % g_nc * P, y = g_y0 + k / g_nc * P;
    int a0 = x < 0 ? -x : 0, a1 = x + P > c->w ? c->w - x : P, n = 0;
    for (int b = 0; b < P; ++b) {
        if (y + b < 0 || y + b >= c->h) continue;
        memcpy(c->mem + (size_t)(y + b) * (size_t)c->stride + (size_t)(x + a0) * 4, px + b * P + a0, (size_t)(a1 - a0) * 4);
        n += a1 - a0;
    }
    return n;
}

static double wave(double r, double front) {
    double l = 1 - fabs(r - front) / WAVE_W;
    return l > 0 ? l : 0;
}

/* The field: dim at rest, brighter and larger on a wave. The waves go outwards from the middle. */
static uint32_t field_key(const cell_t *q, double t, double xs) {
    double l = fmax(wave(q->r, (t - 300) * .75), wave(q->r, (t - T_BELL) * .75));
    if (g_sweep) l = fmax(l, wave(q->r, (t - 200) * 1.5));
    if (t > T_LOOP) l = fmax(l, .8 * wave(q->r, fmod(t - T_LOOP, 1600) * .55));
    double out = xs < 0 ? 0 : ease(seg(t, xs, xs + 350));
    return (uint32_t)lround(l * LEVELS) << 8 | (uint32_t)lround(out * LEVELS);
}

/* The name: it lights up letter by letter, each from its top, and shrinks away from the left. */
static uint32_t name_key(const cell_t *q, double t, double xs) {
    double at = 340 + q->letter * 265 + q->row * 16, size = t < at ? 1 : .62 + .38 * spring(t - at);
    double out = xs < 0 ? 0 : ease(seg(t, xs + 80 + q->col * 5, xs + 330 + q->col * 5));
    return 1u << 31 | (uint32_t)lround(ease(seg(t, at, at + 134)) * 32) << 8 | (uint32_t)lround(size * (1 - out) * 100);
}

static int paint(canvas_t *c, int k, uint32_t key) {
    static uint32_t ready[LEVELS + 1][P * P], ready_key[LEVELS + 1], one[P * P];
    if (key >> 31) {
        uint32_t ink = g_cell[k].letter >= 6 ? C_LIVE : C_INK;
        dot(c, one, P * .94 * (key & 0xFF) / 100.0, mix_rgb(C_OFF, ink, (key >> 8 & 0xFF) / 32.0));
        return put(c, k, one);
    }
    uint32_t n = key >> 8;   /* the field has few kinds of dots at a time: each is made once */
    if (ready_key[n] != key + 1) {
        double l = n / (double)LEVELS, on = 1 - (key & 0xFF) / (double)LEVELS;
        dot(c, ready[n], on <= 0 ? 0 : P * (.3 + .25 * l), mix_rgb(C_BLACK, C_FIELD, (.28 + .72 * l) * on));
        ready_key[n] = key + 1;
    }
    return put(c, k, ready[n]);
}

int scene_update(canvas_t *c, double t, double xs) {
    int px = 0;
    for (int k = 0; k < g_nc * g_nr; ++k) {
        const cell_t *q = &g_cell[k];
        if (g_key[k] == UNSEEN && g_sweep && q->r > (t - 200) * 1.5) continue;
        uint32_t key = q->letter < 0 ? field_key(q, t, xs) : name_key(q, t, xs);
        if (key == g_key[k]) continue;
        g_key[k] = key;
        px += paint(c, k, key);
    }
    return px;
}

/* 1 if the screen shows the first frame (a sample of it, a small difference in colour allowed). */
static int shows_first(const canvas_t *c) {
    uint32_t *ram = calloc((size_t)c->w * (size_t)c->h, 4);
    if (!ram) return 0;
    canvas_t m = {(uint8_t *)ram, c->w * 4, c->w, c->h, c->ro, c->go, c->bo, c->to};
    scene_update(&m, 0, -1);
    int bad = 0, n = 0;
    for (int y = 3; y < c->h; y += 11)
        for (int x = 3; x < c->w; x += 13, ++n) {
            uint32_t a = ram[(size_t)y * (size_t)c->w + (size_t)x];
            uint32_t b = ((const uint32_t *)(const void *)(c->mem + (size_t)y * (size_t)c->stride))[x];
            const int sh[3] = {c->ro, c->go, c->bo};
            for (int s = 0; s < 3; ++s)
                if (abs((int)(a >> sh[s] & 0xFF) - (int)(b >> sh[s] & 0xFF)) > 12) { ++bad; break; }
        }
    free(ram);
    return bad * 50 <= n;
}

int scene_init(canvas_t *c, int keep) {
    if (grid(c) != 0) { scene_free(); return -1; }
    if (!keep) { scene_update(c, 0, -1); return 0; }
    if (shows_first(c)) return 0;   /* g_key now holds the first frame */
    g_sweep = 1;
    memset(g_key, 0xFF, (size_t)g_nc * (size_t)g_nr * sizeof(*g_key));
    fprintf(stderr, "pocket-boot: another picture is on the screen, the first wave takes it away\n");
    return 0;
}

void scene_free(void) {
    free(g_cell);
    free(g_key);
    g_cell = NULL;
    g_key = NULL;
}
