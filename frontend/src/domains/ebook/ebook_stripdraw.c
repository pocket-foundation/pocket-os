/* SPDX-License-Identifier: AGPL-3.0-only */
/* Strip drawing. The screen picture is a ring of rows: a row stays where it
 * was drawn while the strip scrolls, so a frame composes only the rows that
 * came into view (bilinear, from the decoded page) and copies the texture in
 * two parts. Sideways the kept rows are shifted and only the new columns are
 * composed. */
#include "domains/ebook/ebook_strip.h"

#include <stdlib.h>
#include <string.h>

#define MAX_VW 1024
#define MAX_VH 1024

static SDL_Texture  *g_tex;
static SDL_Renderer *g_r;
static Uint32 *g_px;             /* the picture, g_vw x g_vh; the texture is a copy */
static int    g_vw, g_vh, g_pan;
static long   g_drawn[MAX_VH];   /* strip row held by each ring row */
static char   g_ok[MAX_VH];
static Uint32 g_bg, g_wait;
static int    g_xk[4], g_xs[MAX_VW];   /* column table: source px << 8 | fraction, for (source w, strip w, pan, n) */

void svd_invalidate(void) { memset(g_ok, 0, sizeof(g_ok)); }

void svd_free(void) {
    if (g_tex) SDL_DestroyTexture(g_tex);
    g_tex = NULL;
    free(g_px);
    g_px = NULL;
    svd_invalidate();
}

static Uint32 argb(SDL_Color c) { return 0xFF000000u | (Uint32)c.r << 16 | (Uint32)c.g << 8 | c.b; }

static void fill(Uint32 *o, int a, int b, Uint32 c) { for (int x = a; x < b; ++x) o[x] = c; }

/* Source position of output pixel i of n over m source pixels: px << 8 | fraction, inside [0, m - 1]. */
static int spot(int i, int n, int m) {
    long v = ((2L * i + 1) * m * 128) / n - 128;
    if (v < 0) v = 0;
    if (v > (long)(m - 1) * 256) v = (long)(m - 1) * 256;
    return (int)v;
}

/* n output pixels from column `pan` of a strip sw wide. */
static void page_row(Uint32 *o, const sv_vis_t *v, int y, int sw, int pan, int n) {
    if (v->w == sw && v->h - v->bh <= 4 && v->bh - v->h <= 4) {   /* rendered for this size (PDF): as it is */
        const unsigned char *s = v->rgb + ((size_t)(y < v->bh ? y : v->bh - 1) * (size_t)v->w + (size_t)pan) * 3;
        for (int x = 0; x < n; ++x, s += 3) o[x] = 0xFF000000u | (Uint32)s[0] << 16 | (Uint32)s[1] << 8 | s[2];
        return;
    }
    if (g_xk[0] != v->w || g_xk[1] != sw || g_xk[2] != pan || g_xk[3] != n) {
        for (int x = 0; x < n; ++x) g_xs[x] = spot(x + pan, sw, v->w);
        g_xk[0] = v->w; g_xk[1] = sw; g_xk[2] = pan; g_xk[3] = n;
    }
    int sy = spot(y, v->h, v->bh), r0 = sy >> 8;
    unsigned fy = (unsigned)sy & 255u;
    const unsigned char *a = v->rgb + (size_t)r0 * (size_t)v->w * 3;
    const unsigned char *b = r0 + 1 < v->bh ? a + (size_t)v->w * 3 : a;
    for (int x = 0; x < n; ++x) {
        int i = (g_xs[x] >> 8) * 3, k = (g_xs[x] >> 8) + 1 < v->w ? 3 : 0;
        unsigned fx = (unsigned)g_xs[x] & 255u, c[3];
        for (int q = 0; q < 3; ++q) {
            unsigned t = a[i + q] * (256u - fx) + a[i + k + q] * fx, u = b[i + q] * (256u - fx) + b[i + k + q] * fx;
            c[q] = (t * (256u - fy) + u * fy + 32768u) >> 16;
        }
        o[x] = 0xFF000000u | c[0] << 16 | c[1] << 8 | c[2];
    }
}

static void upload(int ring, int n) {
    SDL_Rect a = {0, ring, g_vw, n};
    SDL_UpdateTexture(g_tex, &a, g_px + (size_t)ring * (size_t)g_vw, g_vw * 4);
}

/* Columns [a, b) of screen rows [y0, y1), one run in the ring. */
static void compose(int y0, int y1, long row, int a, int b) {
    int vh = g_vh, ring = (int)(((row + y0) % vh + vh) % vh), vi = 0;
    int full = sv_width_px(), sw = full < g_vw ? full : g_vw, x0 = (g_vw - sw) / 2;
    int l = a > x0 ? a : x0, e = b < x0 + sw ? b : x0 + sw;   /* the part on the strip */
    sv_vis_t v;
    int have = sv_visible(0, &v);
    for (int y = y0; y < y1; ++y) {
        Uint32 *o = g_px + (size_t)(ring + y - y0) * (size_t)g_vw;
        while (have && y >= v.y + v.h) have = sv_visible(++vi, &v);
        fill(o, a, b < x0 ? b : x0, g_bg);
        fill(o, a > x0 + sw ? a : x0 + sw, b, g_bg);
        if (!have) fill(o, l, e, g_bg);
        else if (v.st != SV_SHOWN) fill(o, l, e, g_wait);
        else if (l < e) page_row(o + l, &v, y - v.y, full, g_pan + l - x0, e - l);
        g_drawn[ring + y - y0] = row + y;
        g_ok[ring + y - y0] = 1;
    }
}

/* The strip moved d px sideways: 1 when the kept rows were shifted (all to be uploaded). */
static int shift(int d, long row, int split) {
    int vh = g_vh, vw = g_vw, m = d < 0 ? -d : d;
    if (m >= vw) { svd_invalidate(); return 0; }
    for (int i = 0; i < vh; ++i) {
        int y = (i - split + vh) % vh;
        if (g_ok[i] && g_drawn[i] != row + y) g_ok[i] = 0;   /* scrolled off */
        Uint32 *o = g_px + (size_t)i * (size_t)vw;
        if (g_ok[i]) memmove(d > 0 ? o : o + m, d > 0 ? o + m : o, (size_t)(vw - m) * 4);
    }
    for (int y = 0; y < vh;) {
        int i = (split + y) % vh, e = y;
        while (e < vh && i < vh && g_ok[i]) { ++e; ++i; }
        if (e > y) compose(y, e, row, d > 0 ? vw - m : 0, d > 0 ? vw : m);
        y = e > y ? e : y + 1;
    }
    return 1;
}

void svd_render(SDL_Renderer *r, int top, int vh, SDL_Color bg, SDL_Color wait) {
    int vw = MAX_VW;
    if (vh < 1 || vh > MAX_VH) return;
    if (g_tex && (g_r != r || g_vw != vw || g_vh != vh)) svd_free();
    if (!g_tex) {
        g_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, vw, vh);
        if (!g_tex) return;
        SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_NONE);
        g_r = r; g_vw = vw; g_vh = vh;
        svd_invalidate();
        g_px = malloc((size_t)vw * (size_t)vh * 4);
        if (!g_px) { svd_free(); return; }
    }
    if (g_bg != argb(bg) || g_wait != argb(wait)) { g_bg = argb(bg); g_wait = argb(wait); svd_invalidate(); }
    long row = sv_row();
    int split = (int)((row % vh + vh) % vh);   /* ring row of the screen top */
    int d = sv_pan_x() - g_pan, all;
    g_pan += d;
    all = d && shift(d, row, split);
    for (int y = 0; y < vh;) {
        int i = (split + y) % vh;
        if (g_ok[i] && g_drawn[i] == row + y) { ++y; continue; }
        int e = y;
        do { ++e; ++i; } while (e < vh && i < vh && !(g_ok[i] && g_drawn[i] == row + e));
        compose(y, e, row, 0, vw);
        if (!all) upload((split + y) % vh, e - y);
        y = e;
    }
    if (all) upload(0, vh);
    SDL_Rect s0 = {0, split, vw, vh - split}, d0 = {0, top, vw, vh - split};
    SDL_RenderCopy(r, g_tex, &s0, &d0);
    if (split) {
        SDL_Rect s1 = {0, 0, vw, split}, d1 = {0, top + vh - split, vw, split};
        SDL_RenderCopy(r, g_tex, &s1, &d1);
    }
}
