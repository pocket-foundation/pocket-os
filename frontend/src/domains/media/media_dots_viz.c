/* SPDX-License-Identifier: AGPL-3.0-only */
/* The five visualisers of the new Console UI, drawn with round dots on a grid 64 across: bars with peaks, a sun over
 * waves, a rolling floor, lanterns and a moon. The levels come from media_viz.c. Dots under each other with one colour
 * are one copy of a kept strip, so a full screen costs a few hundred copies. */
#include "domains/media/media_dots.h"

#include <math.h>
#include <string.h>

#define COLS 64
#define ROWS 48
#define BANDS 40
#define SIZES 10   /* dot radii, 0.05 to 0.50 of the pitch */

static struct { SDL_Texture *t; SDL_Renderer *r; int p; } g_strip[2];   /* fullscreen and the small preview */

typedef struct { SDL_Renderer *r; SDL_Texture *t; int x, y, p, rows; } grid_t;

static SDL_Texture *strip(SDL_Renderer *r, int p) {
    int s = p >= 10 ? 0 : 1;
    if (g_strip[s].t && g_strip[s].r == r && g_strip[s].p == p) return g_strip[s].t;
    if (g_strip[s].t && g_strip[s].r == r) SDL_DestroyTexture(g_strip[s].t);
    g_strip[s].t = NULL;
    SDL_Surface *f = SDL_CreateRGBSurfaceWithFormat(0, p * SIZES, p * ROWS, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!f) return NULL;
    for (int y = 0; y < f->h; ++y) for (int x = 0; x < f->w; ++x) {
        float rad = 0.05f * (float)(x / p + 1) * (float)p, dx = (float)(x % p) + 0.5f - (float)p / 2, dy = (float)(y % p) + 0.5f - (float)p / 2;
        float a = rad + 0.5f - sqrtf(dx * dx + dy * dy);
        a = a < 0 ? 0 : a > 1 ? 1 : a;
        if (rad < 0.7f) a *= rad / 0.7f;
        ((Uint32 *)(void *)((Uint8 *)f->pixels + y * f->pitch))[x] = ((Uint32)(a * 255.0f) << 24) | 0xFFFFFFu;
    }
    SDL_Texture *t = SDL_CreateTextureFromSurface(r, f);
    SDL_FreeSurface(f);
    if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    g_strip[s].t = t; g_strip[s].r = r; g_strip[s].p = p;
    return t;
}

void md_viz_shutdown(void) {
    for (int i = 0; i < 2; ++i) if (g_strip[i].t) SDL_DestroyTexture(g_strip[i].t);
    memset(g_strip, 0, sizeof(g_strip));
}

static void tint(const grid_t *g, SDL_Color c) { SDL_SetTextureColorMod(g->t, c.r, c.g, c.b); }

/* n dots down from (x, y); rad in parts of the pitch. */
static void run(const grid_t *g, int x, int y, int n, float rad) {
    if (y < 0) { n += y; y = 0; }
    if (y + n > g->rows) n = g->rows - y;
    if (x < 0 || x >= COLS || n <= 0) return;
    int s = (int)(rad * 20.0f + 0.5f) - 1;
    s = s < 0 ? 0 : s >= SIZES ? SIZES - 1 : s;
    SDL_Rect a = {s * g->p, 0, g->p, n * g->p}, b = {g->x + x * g->p, g->y + y * g->p, g->p, n * g->p};
    SDL_RenderCopy(g->r, g->t, &a, &b);
}

static float at(const float *v, float u) {
    u = (u < 0 ? 0 : u > 1 ? 1 : u) * (BANDS - 1);
    int i = (int)u;
    return i + 1 < BANDS ? v[i] + (v[i + 1] - v[i]) * (u - (float)i) : v[BANDS - 1];
}

static void peaks(const grid_t *g, const float *lv, const float *hold, const theme_t *th) {
    int base = g->rows - 2, top = -1, tx = 0;
    int pk[31];
    tint(g, th->text);
    for (int i = 0; i < 31; ++i) {
        int h = (int)(at(lv, (float)i / 30) * (float)(g->rows - 6) + 0.5f);
        pk[i] = (int)(at(hold, (float)i / 30) * (float)(g->rows - 6) + 0.5f) + 1;
        if (pk[i] <= h) pk[i] = h + 1;
        run(g, 1 + i * 2, base - h + 1, h, 0.42f);
        if (pk[i] > top) { top = pk[i]; tx = i; }
    }
    tint(g, th->muted);
    for (int i = 0; i < 31; ++i) if (i != tx) run(g, 1 + i * 2, base - pk[i], 1, 0.45f);
    tint(g, DOTS_LIVE);
    run(g, 1 + tx * 2, base - top, 1, 0.5f);
}

static void horizon(const grid_t *g, const float *lv, const float *hold, const float *slow, float beat, const theme_t *th) {
    int base = g->rows - 1, y0[COLS], y1[COLS], y2[COLS];
    float r = 7.0f + beat * 2.4f, cy = (float)g->rows * 0.42f;
    for (int x = 0; x < COLS; ++x) {
        float u = (float)x / (COLS - 1), m = u < 0.5f ? 1 - 2 * u : 2 * u - 1;   /* the bass in the middle, the same to both sides */
        y0[x] = base - 13 - (int)(at(slow, m) * 9);
        y1[x] = base - 8 - (int)(at(hold, 1 - m) * 6);
        y2[x] = base - 4 - (int)(at(lv, u) * 5);
    }
    tint(g, th->text);
    for (int x = 0; x < COLS; ++x) {
        float dx = (float)x - 31.5f, h = r * r - dx * dx;
        int sun = h > 0 ? (int)(cy - sqrtf(h) + 0.999f) : g->rows, from = sun < y0[x] ? sun : y0[x];
        if (h > 0) {   /* the sun may float over the back wave */
            int end = (int)(cy + sqrtf(h)) + 1;
            if (end < y0[x]) { run(g, x, sun, end - sun, 0.4f); from = y0[x]; }
        }
        run(g, x, from, y1[x] - from, 0.4f);
    }
    tint(g, th->muted);
    for (int x = 0; x < COLS; ++x) run(g, x, y1[x], y2[x] - y1[x], 0.4f);
    tint(g, th->track);
    for (int x = 0; x < COLS; ++x) run(g, x, y2[x], g->rows - y2[x], 0.4f);
    tint(g, DOTS_LIVE);
    for (int x = 29; x < 35; ++x) for (int y = (int)cy - 2; y <= (int)cy + 3; ++y)
        if (hypotf((float)x - 31.5f, (float)y - cy) < 1.8f && y < y1[x]) run(g, x, y, 1, 0.46f);
}

static void floor_grid(const grid_t *g, double t, float loud, float beat, const theme_t *th) {
    float amp = 0.35f + loud * 1.4f + beat * 0.2f, cx[COLS];
    if (amp > 1) amp = 1;
    for (int x = 0; x < COLS; ++x) cx[x] = cosf((float)x * 0.09f + (float)fmod(t * 0.5, 6.283185307));
    float ph = (float)fmod(t * 2.6, 6.283185307);
    for (int pass = 0; pass < 3; ++pass) {   /* one colour at a time */
        tint(g, pass == 0 ? th->muted : pass == 1 ? th->text : DOTS_LIVE);
        for (int y = 0; y < g->rows; ++y) for (int x = 0; x < COLS; ++x) {
            float dx = (float)x - 31.5f, dy = ((float)y - (float)g->rows / 2) * 1.25f, d = sqrtf(dx * dx + dy * dy);
            float a = 0.5f + 0.5f * amp * sinf(d * 0.42f - ph) * cx[x];
            int k = d < 1.6f ? 2 : a > 0.55f ? 1 : 0;
            if (k == pass) run(g, x, y, 1, k == 2 ? 0.45f : 0.07f + 0.41f * a * a);
        }
    }
}

static void lanterns(const grid_t *g, double t, const float *lv, const theme_t *th) {
    for (int i = 0; i < 7; ++i) {
        float x0 = 5.0f + (float)i * 9, cx = x0 + sinf((float)t * 0.8f + (float)i), l = at(lv, (float)i / 7 + 0.04f) * 1.25f;
        int cy = (int)((float)g->rows * 0.38f) + i % 3 * 4, ix = (int)(cx + 0.5f);
        tint(g, th->track);
        for (int y = 0; y < cy - 6; ++y) run(g, (int)(x0 + (cx - x0) * (float)y / (float)cy + 0.5f), y, 1, 0.25f);
        for (int on = 0; on < 2; ++on) {
            tint(g, on ? (i == 3 ? DOTS_LIVE : th->text) : th->track);
            for (int x = -4; x <= 4; ++x) for (int y = -5; y <= 5; ++y) {
                float d = hypotf((float)x / 3.6f, (float)y / 4.8f);
                if (d < 1 && (d < l) == on) run(g, ix + x, cy + y, 1, 0.42f);
            }
        }
        tint(g, th->muted);
        for (int x = -1; x <= 1; ++x) { run(g, ix + x, cy - 6, 1, 0.42f); run(g, ix + x, cy + 6, 1, 0.42f); }
    }
}

static int cloud(int x, int y, double t, int cy) {
    for (int k = 0; k < 3; ++k) {
        int bx = (int)floor(fmod(k * 26 + t * 1.6, 84.0) - 12 + 0.5), by = cy + 3 + k * 4, a = x - bx, b = y - by;
        if (a < 0 || a >= 18 || b < 0 || b >= 4) continue;
        if (hypotf(((float)a - 9) / 9, ((float)b - 3) / 3.6f) < 1 || hypotf(((float)a - 12) / 5, ((float)b - 1) / 3) < 1) return 1;
    }
    return 0;
}

static void moon(const grid_t *g, double t, float loud, const theme_t *th) {
    static const int STAR[6][2] = {{8, 4}, {14, 12}, {51, 6}, {57, 15}, {45, 3}, {20, 3}};
    int cy = (int)((float)g->rows * 0.46f), awake = loud > 0.24f;   /* it closes its eyes when it gets quiet */
    tint(g, th->text);
    for (int y = -11; y <= 11; ++y) for (int x = -11; x <= 11; ++x) {
        float ax = fabsf((float)x), e = fabsf(ax - 4.5f);
        if (hypotf((float)x, (float)y) > 11.3f || (e < 1.6f && y == -1) || (awake && e < 1 && (y == -2 || y == -3))) continue;
        if ((y == 5 && ax < 3) || (y == 4 && (int)ax == 3) || cloud(32 + x, cy + y, t, cy)) continue;
        run(g, 32 + x, cy + y, 1, 0.44f);
    }
    tint(g, th->muted);
    for (int y = cy + 3; y < cy + 15; ++y) for (int x = 0; x < COLS; ++x) if (cloud(x, y, t, cy)) run(g, x, y, 1, 0.4f);
    for (int i = 0; i < 6; ++i) {
        tint(g, i == 2 ? DOTS_LIVE : th->muted);
        run(g, STAR[i][0], STAR[i][1], 1, (i + (int)t) % 3 == 0 ? 0.4f : 0.24f);
    }
}

void md_viz(SDL_Renderer *r, SDL_Rect q, int style, double t, const float *lv, const float *hold, const float *slow, float loud, float beat, const theme_t *th) {
    grid_t g = {r, NULL, 0, q.y, q.w / COLS, 0};
    if (g.p < 2 || !(g.t = strip(r, g.p))) return;
    g.rows = q.h / g.p < ROWS ? q.h / g.p : ROWS;
    g.x = q.x + (q.w - g.p * COLS) / 2;
    switch (style) {
    case VIZ_PEAKS:    peaks(&g, lv, hold, th); break;
    case VIZ_HORIZON:  horizon(&g, lv, hold, slow, beat, th); break;
    case VIZ_GRID:     floor_grid(&g, t, loud, beat, th); break;
    case VIZ_LANTERNS: lanterns(&g, t, lv, th); break;
    default:           moon(&g, t, loud, th); break;
    }
}
