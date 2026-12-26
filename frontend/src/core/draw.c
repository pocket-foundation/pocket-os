/* SPDX-License-Identifier: AGPL-3.0-only */
/* Anti-aliased flat primitives for the software renderer (device) and the
 * accelerated desktop renderer. Solid spans are SDL_RenderFillRect; only the
 * corner-arc edge pixels are blended, with exact per-scanline horizontal
 * coverage averaged over DRAW_AA_SUB vertical subsamples. */
#include "core/draw.h"

#include <string.h>

#define DRAW_AA_SUB 8

/* Horizontal inset of a rounded box's edge at local height v (0..H). */
static double edge_inset(double v, double H, double R) {
    double d = 0.0;
    if (v < R) d = R - v;
    else if (v > H - R) d = v - (H - R);
    if (d <= 0.0) return 0.0;
    if (d >= R) return R;
    return R - sqrt(R * R - d * d);
}

static double seg_cov(int px, double a, double b) {
    double lo = px > a ? px : a, hi = (px + 1) < b ? (px + 1) : b;
    double c = hi - lo;
    return c < 0.0 ? 0.0 : (c > 1.0 ? 1.0 : c);
}

/* Edge pixels are batched into DRAW_AA_LEVELS alpha buckets and flushed with
 * one SDL_RenderDrawPoints call per bucket (per shape). */
#define DRAW_AA_LEVELS 32
#define DRAW_AA_BUCKET 512
static SDL_Point g_pts[DRAW_AA_LEVELS][DRAW_AA_BUCKET];
static int       g_npts[DRAW_AA_LEVELS];
static SDL_Color g_pc;

static void flush_bucket(SDL_Renderer *r, int q) {
    if (g_npts[q] <= 0) return;
    int a = (g_pc.a * q) / (DRAW_AA_LEVELS - 1);
    if (a > 0) {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, g_pc.r, g_pc.g, g_pc.b, (Uint8)a);
        SDL_RenderDrawPoints(r, g_pts[q], g_npts[q]);
    }
    g_npts[q] = 0;
}

static void flush_points(SDL_Renderer *r) {
    for (int q = 0; q < DRAW_AA_LEVELS; ++q) flush_bucket(r, q);
}

static void plot(SDL_Renderer *r, int x, int y, SDL_Color c, double cov) {
    int q = (int)(cov * (DRAW_AA_LEVELS - 1) + 0.5);
    if (q <= 0) return;
    if (q >= DRAW_AA_LEVELS) q = DRAW_AA_LEVELS - 1;
    g_pc = c;
    if (g_npts[q] >= DRAW_AA_BUCKET) flush_bucket(r, q);
    g_pts[q][g_npts[q]++] = (SDL_Point){x, y};
}

static void span(SDL_Renderer *r, int x, int y, int w, int h, SDL_Color c) {
    if (w <= 0 || h <= 0) return;
    /* opaque spans skip blending (much cheaper on the software renderer) */
    SDL_SetRenderDrawBlendMode(r, c.a == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_Rect rc = {x, y, w, h};
    SDL_RenderFillRect(r, &rc);
}

/* One scanline of a filled (ins_i == NULL) or hollow rounded box. Outer edge is
 * [ins_o, w - ins_o); a hollow row removes [ins_i, w - ins_i). */
static void aa_row(SDL_Renderer *r, int x, int y, int w,
                   const double *ins_o, const double *ins_i, SDL_Color c) {
    double mn_o = ins_o[0], mx_o = ins_o[0], mx_i = ins_i ? ins_i[0] : 0.0;
    for (int s = 1; s < DRAW_AA_SUB; ++s) {
        if (ins_o[s] < mn_o) mn_o = ins_o[s];
        if (ins_o[s] > mx_o) mx_o = ins_o[s];
        if (ins_i && ins_i[s] > mx_i) mx_i = ins_i[s];
    }
    int l0 = (int)floor(mn_o), l1 = ins_i ? (int)ceil(mx_i) : (int)ceil(mx_o);
    if (l1 > (w + 1) / 2) l1 = (w + 1) / 2;
    int r0 = w - l1, r1 = w - l0;
    if (!ins_i) {
        int f0 = (int)ceil(mx_o);
        span(r, x + f0, y, w - 2 * f0, 1, c);
        l1 = f0 < l1 ? f0 : l1;
        r0 = w - l1;
    }
    for (int pass = 0; pass < 2; ++pass) {
        int a = pass ? (r0 > l1 ? r0 : l1) : l0, b = pass ? r1 : l1;
        for (int px = a; px < b; ++px) {
            double cov = 0.0;
            for (int s = 0; s < DRAW_AA_SUB; ++s) {
                cov += seg_cov(px, ins_o[s], w - ins_o[s]);
                if (ins_i) cov -= seg_cov(px, ins_i[s], w - ins_i[s]);
            }
            cov /= DRAW_AA_SUB;
            plot(r, x + px, y, c, cov);
        }
    }
}

static double clamp_rad(int w, int h, int rad) {
    double R = rad;
    if (R * 2.0 > w) R = w / 2.0;
    if (R * 2.0 > h) R = h / 2.0;
    return R;
}

/* ---- quadrant texture cache ----
 * A rounded box (or ring) of 2cr x 2cr with radius R holds all four corner
 * quadrants. It is rendered once per (2R, thick) as a white texture whose alpha
 * is the AA coverage, then tinted with colour/alpha mod. A rounded shape then
 * costs 4 texture copies + 3 fills instead of one call per edge pixel. */
#define DRAW_CACHE_MAX  48
#define DRAW_CACHE_RMAX 40   /* larger radii: per-row path is cheaper than big blits */

typedef struct { int r2, thick; SDL_Texture *tex; } corner_tex_t;
static corner_tex_t   g_cache[DRAW_CACHE_MAX];
static int            g_cache_n, g_cache_next;
static SDL_Renderer  *g_cache_owner;
static int            g_focus_hidden;

void kb_focus_suppress(int on) {
    g_focus_hidden += on ? 1 : -1;
    if (g_focus_hidden < 0) g_focus_hidden = 0;
}
void kb_focus_suppress_reset(void) { g_focus_hidden = 0; }
int  kb_focus_suppressed(void)     { return g_focus_hidden > 0; }

void fun_shutdown(void);   /* core/fun.h: sticker + pattern textures go with the corner cache */

void draw_shutdown(void) {
    fun_shutdown();
    for (int i = 0; i < g_cache_n; ++i)
        if (g_cache[i].tex) SDL_DestroyTexture(g_cache[i].tex);
    g_cache_n = g_cache_next = 0;
    g_cache_owner = NULL;
}

/* Coverage of every pixel in one row (same maths as aa_row). */
static void cov_row(Uint32 *dst, int w, const double *ins_o, const double *ins_i) {
    for (int px = 0; px < w; ++px) {
        double cov = 0.0;
        for (int s = 0; s < DRAW_AA_SUB; ++s) {
            cov += seg_cov(px, ins_o[s], w - ins_o[s]);
            if (ins_i) cov -= seg_cov(px, ins_i[s], w - ins_i[s]);
        }
        cov /= DRAW_AA_SUB;
        int a = (int)(cov * 255.0 + 0.5);
        a = a < 0 ? 0 : (a > 255 ? 255 : a);
        dst[px] = ((Uint32)a << 24) | 0x00FFFFFFu;
    }
}

static SDL_Texture *corner_tex(SDL_Renderer *r, double R, int thick, int *out_cr) {
    int r2 = (int)(R * 2.0 + 0.5), cr = (int)ceil(R);
    if (thick > 0 && thick > cr) cr = thick;
    *out_cr = cr;
    if (r != g_cache_owner) {
        /* Different renderer: the old textures belong to (and are freed with)
         * the old renderer, so forget them instead of destroying through a
         * possibly dead renderer. draw_shutdown() before SDL_DestroyRenderer. */
        memset(g_cache, 0, sizeof(g_cache));
        g_cache_n = g_cache_next = 0;
        g_cache_owner = r;
    }
    for (int i = 0; i < g_cache_n; ++i)
        if (g_cache[i].r2 == r2 && g_cache[i].thick == thick) return g_cache[i].tex;
    int n = 2 * cr;
    SDL_Surface *sf = SDL_CreateRGBSurfaceWithFormat(0, n, n, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!sf) return NULL;
    double Ri = R - thick > 0.0 ? R - thick : 0.0, io[DRAW_AA_SUB], ii[DRAW_AA_SUB];
    for (int j = 0; j < n; ++j) {
        int inner = thick > 0 && j >= thick && j < n - thick;
        for (int s = 0; s < DRAW_AA_SUB; ++s) {
            double v = j + (s + 0.5) / DRAW_AA_SUB;
            io[s] = edge_inset(v, n, R);
            if (inner) ii[s] = thick + (Ri > 0.0 ? edge_inset(v - thick, n - 2 * thick, Ri) : 0.0);
        }
        cov_row((Uint32 *)((Uint8 *)sf->pixels + j * sf->pitch), n, io,
                thick > 0 ? (inner ? ii : NULL) : NULL);
    }
    SDL_Texture *tex = SDL_CreateTextureFromSurface(r, sf);
    SDL_FreeSurface(sf);
    if (!tex) return NULL;
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    int slot = g_cache_n < DRAW_CACHE_MAX ? g_cache_n++ : g_cache_next;
    if (slot == g_cache_next && g_cache_n == DRAW_CACHE_MAX) {
        if (g_cache[slot].tex) SDL_DestroyTexture(g_cache[slot].tex);
        g_cache_next = (g_cache_next + 1) % DRAW_CACHE_MAX;
    }
    g_cache[slot] = (corner_tex_t){r2, thick, tex};
    return tex;
}

/* Blits the four quadrants of a cached texture at the corners of (x,y,w,h). */
static void blit_corners(SDL_Renderer *r, SDL_Texture *t, int cr, int x, int y, int w, int h,
                         SDL_Color c) {
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    const int sx[4] = {0, cr, 0, cr}, sy[4] = {0, 0, cr, cr};
    const int dx[4] = {x, x + w - cr, x, x + w - cr}, dy[4] = {y, y, y + h - cr, y + h - cr};
    for (int i = 0; i < 4; ++i) {
        SDL_Rect src = {sx[i], sy[i], cr, cr}, dst = {dx[i], dy[i], cr, cr};
        SDL_RenderCopy(r, t, &src, &dst);
    }
}

void draw_rrect(SDL_Renderer *r, int x, int y, int w, int h, int rad, SDL_Color c) {
    if (w <= 0 || h <= 0 || c.a == 0) return;
    if (rad <= 0) { draw_rect(r, x, y, w, h, c); return; }
    SDL_BlendMode old;
    SDL_GetRenderDrawBlendMode(r, &old);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    double R = clamp_rad(w, h, rad);
    int cr = (int)ceil(R);
    if (R <= DRAW_CACHE_RMAX && w >= 2 * cr && h >= 2 * cr) {
        int tcr;
        SDL_Texture *t = corner_tex(r, R, 0, &tcr);
        if (t) {
            blit_corners(r, t, tcr, x, y, w, h, c);
            span(r, x + cr, y, w - 2 * cr, cr, c);
            span(r, x, y + cr, w, h - 2 * cr, c);
            span(r, x + cr, y + h - cr, w - 2 * cr, cr, c);
            SDL_SetRenderDrawBlendMode(r, old);
            return;
        }
    }
    double ins[DRAW_AA_SUB];
    for (int j = 0; j < h; ++j) {
        if (j >= cr && j < h - cr) {   /* straight middle band: one fill */
            span(r, x, y + j, w, h - 2 * cr, c);
            j = h - cr - 1;
            continue;
        }
        for (int s = 0; s < DRAW_AA_SUB; ++s)
            ins[s] = edge_inset(j + (s + 0.5) / DRAW_AA_SUB, h, R);
        aa_row(r, x, y + j, w, ins, NULL, c);
    }
    flush_points(r);
    SDL_SetRenderDrawBlendMode(r, old);
}

void draw_ring(SDL_Renderer *r, int x, int y, int w, int h, int rad, int thick, SDL_Color c) {
    if (w <= 0 || h <= 0 || thick <= 0 || c.a == 0) return;
    if (thick * 2 >= w || thick * 2 >= h) { draw_rrect(r, x, y, w, h, rad, c); return; }
    SDL_BlendMode old;
    SDL_GetRenderDrawBlendMode(r, &old);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    double R = rad > 0 ? clamp_rad(w, h, rad) : 0.0;
    double Ri = R - thick > 0.0 ? R - thick : 0.0;
    int ih = h - 2 * thick;
    int tcr0 = (int)ceil(R) > thick ? (int)ceil(R) : thick;
    if (R <= DRAW_CACHE_RMAX && w >= 2 * tcr0 && h >= 2 * tcr0) {
        int cr;
        SDL_Texture *t = corner_tex(r, R, thick, &cr);
        if (t) {
            blit_corners(r, t, cr, x, y, w, h, c);
            span(r, x + cr, y, w - 2 * cr, thick, c);
            span(r, x + cr, y + h - thick, w - 2 * cr, thick, c);
            span(r, x, y + cr, thick, h - 2 * cr, c);
            span(r, x + w - thick, y + cr, thick, h - 2 * cr, c);
            SDL_SetRenderDrawBlendMode(r, old);
            return;
        }
    }
    int straight = (int)ceil(R);
    if (thick + (int)ceil(Ri) > straight) straight = thick + (int)ceil(Ri);
    double io[DRAW_AA_SUB], ii[DRAW_AA_SUB];
    for (int j = 0; j < h; ++j) {
        if (j >= straight && j < h - straight) {  /* straight sides: two strips */
            span(r, x, y + j, thick, h - 2 * straight, c);
            span(r, x + w - thick, y + j, thick, h - 2 * straight, c);
            j = h - straight - 1;
            continue;
        }
        int inner = (j >= thick && j < h - thick);
        for (int s = 0; s < DRAW_AA_SUB; ++s) {
            double v = j + (s + 0.5) / DRAW_AA_SUB;
            io[s] = R > 0.0 ? edge_inset(v, h, R) : 0.0;
            if (inner) ii[s] = thick + (Ri > 0.0 ? edge_inset(v - thick, ih, Ri) : 0.0);
        }
        aa_row(r, x, y + j, w, io, inner ? ii : NULL, c);
    }
    flush_points(r);
    SDL_SetRenderDrawBlendMode(r, old);
}

void draw_disc(SDL_Renderer *r, int cx, int cy, int d, SDL_Color c) {
    if (d <= 0) return;
    draw_rrect(r, cx - d / 2, cy - d / 2, d, d, (d + 1) / 2, c);
}

void draw_tri(SDL_Renderer *r, float x0, float y0, float x1, float y1,
              float x2, float y2, SDL_Color c) {
    SDL_Vertex v[3] = {
        {{x0, y0}, c, {0, 0}}, {{x1, y1}, c, {0, 0}}, {{x2, y2}, c, {0, 0}},
    };
    SDL_BlendMode old;
    SDL_GetRenderDrawBlendMode(r, &old);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, NULL, v, 3, NULL, 0);
    SDL_SetRenderDrawBlendMode(r, old);
}
