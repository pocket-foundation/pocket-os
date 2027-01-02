/* SPDX-License-Identifier: AGPL-3.0-only */
/* Scales a game picture of the cpu into a page of the panel, with helper threads (retroarch_paint.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/retroarch_paint.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_area.h"
#include "domains/games/retroarch_bezel.h"
#include "domains/games/retroarch_duo_art.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_lcd.h"
#include "core/vblank.h"

#include <math.h>
#include <string.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

#define MAX_W RA_LCD_MAX_W

static const uint32_t *g_hud;
static int g_hud_pitch, g_hud_rows, g_hud_x0, g_hud_x1;

void retroarch_direct_hud(const uint32_t *px, int pitch_px, int rows, int x0, int x1) {
    g_hud = px; g_hud_pitch = pitch_px; g_hud_rows = rows; g_hud_x0 = x0; g_hud_x1 = x1;
}

static void hud_row(uint32_t *d, int y) {
    const uint32_t *s = g_hud + (size_t)y * (size_t)g_hud_pitch;
    for (int x = g_hud_x0; x < g_hud_x1; ++x)
        if (s[x] >= 0x80000000u) d[x] = s[x] | 0xFF000000u;
}

/* One band of the picture. */
typedef struct {
    uint8_t *base; int stride;
    const uint32_t *src; unsigned w, h;
    SDL_Rect d;
    int fw, y0, y1;
    int lcd, bezel;   /* a handheld screen look; the bezel's shadow falls on the picture */
    int even;         /* sharp, with pixels of even width (retroarch_area.h) */
    int dim;          /* of 256: how bright, 0 = as it is */
    const uint32_t *pen; int pen_x, pen_y;   /* lies over the picture (retroarch_duo_art.h); its top left, from the picture's */
} band_t;
/* All of a page: one picture, or two screens with the strip beside them. */
typedef struct {
    band_t b[2]; int n, duo;
    const uint32_t *strip;
    int s0, s1;   /* these rows of it */
} job_t;

static int g_xmap[MAX_W];
static uint8_t g_xf[MAX_W];   /* soft: x of the left pixel is g_xsoft, weight of the right one 0..127 */
static int g_xsoft[MAX_W];

static uint32_t mix(uint32_t a, uint32_t b, uint32_t f) {   /* f / 128 of b */
    uint32_t rb = ((a & 0xFF00FFu) * (128 - f) + (b & 0xFF00FFu) * f) >> 7 & 0xFF00FFu;
    uint32_t g = ((a & 0x00FF00u) * (128 - f) + (b & 0x00FF00u) * f) >> 7 & 0x00FF00u;
    return 0xFF000000u | rb | g;
}

/* Position of destination pixel i of n on a source of m, centres aligned: pixel and weight. */
static int soft_pos(int i, int n, int m, unsigned *f) {
    int p = (int)((((int64_t)(2 * i + 1) * m * 128) / n - 128) / 2);
    if (p < 0) p = 0;
    if (p > (m - 1) * 128) p = (m - 1) * 128;
    *f = (unsigned)p & 127u;
    return p >> 7;
}

static void mix_rows(uint32_t *d, const uint32_t *a, const uint32_t *b, int n, unsigned f) {
    int x = 0;
#ifdef __ARM_NEON
    const uint8x8_t fa = vdup_n_u8((uint8_t)(128 - f)), fb = vdup_n_u8((uint8_t)f);
    for (; x + 4 <= n; x += 4) {
        uint8x16_t p = vld1q_u8((const uint8_t *)(a + x)), q = vld1q_u8((const uint8_t *)(b + x));
        uint8x8_t lo = vshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(p), fa), vget_low_u8(q), fb), 7);
        uint8x8_t hi = vshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(p), fa), vget_high_u8(q), fb), 7);
        vst1q_u8((uint8_t *)(d + x), vcombine_u8(lo, hi));
    }
#endif
    for (; x < n; ++x) d[x] = mix(a[x], b[x], f);
}

static void soft_stretch(const band_t *b, int sy, uint32_t *out) {
    const uint32_t *s = b->src + (size_t)sy * b->w;
    for (int x = 0; x < b->d.w; ++x) {
        int i = g_xsoft[x];
        out[x] = g_xf[x] ? mix(s[i], s[i + 1], g_xf[x]) : s[i];
    }
}

/* Each source row is stretched once; a screen row is a mix of the two around it. */
static void soft_row(const band_t *b, int y, uint32_t *line, uint32_t keep[2][MAX_W], int have[2]) {
    unsigned f;
    int sy = soft_pos(y, b->d.h, (int)b->h, &f);
    for (int k = sy; k <= sy + (f != 0); ++k)
        if (have[k & 1] != k) { soft_stretch(b, k, keep[k & 1]); have[k & 1] = k; }
    if (f) mix_rows(line, keep[sy & 1], keep[(sy + 1) & 1], b->d.w, f);
    else memcpy(line, keep[sy & 1], (size_t)b->d.w * 4);
}

/* As large as the panel shows it: straight across, with the next lines already on their way from slow memory. */
static void copy_row(uint32_t *d, const uint32_t *s, int n) {
    int x = 0;
#ifdef __ARM_NEON
    for (; x + 16 <= n; x += 16) {
        __builtin_prefetch(s + x + 96);
        uint32x4_t p = vld1q_u32(s + x), q = vld1q_u32(s + x + 4), t = vld1q_u32(s + x + 8), u = vld1q_u32(s + x + 12);
        vst1q_u32(d + x, p); vst1q_u32(d + x + 4, q); vst1q_u32(d + x + 8, t); vst1q_u32(d + x + 12, u);
    }
#endif
    for (; x < n; ++x) d[x] = s[x];
}

static void dim_row(uint32_t *d, int n, int k) {
    int x = 0;
#ifdef __ARM_NEON
    const uint8x8_t f = vdup_n_u8((uint8_t)k);
    for (; x + 4 <= n; x += 4) {
        uint8x16_t p = vld1q_u8((const uint8_t *)(d + x));
        uint8x16_t o = vcombine_u8(vshrn_n_u16(vmull_u8(vget_low_u8(p), f), 8), vshrn_n_u16(vmull_u8(vget_high_u8(p), f), 8));
        vst1q_u32(d + x, vorrq_u32(vreinterpretq_u32_u8(o), vdupq_n_u32(0xFF000000u)));
    }
#endif
    for (; x < n; ++x) d[x] = 0xFF000000u | (((d[x] & 0xFF00FFu) * (uint32_t)k) >> 8 & 0xFF00FFu) | (((d[x] & 0x00FF00u) * (uint32_t)k) >> 8 & 0x00FF00u);
}

static void pen_row(const band_t *b, int y, uint32_t *d) {
    const uint32_t *s = b->pen + (size_t)(y - b->pen_y) * DUO_PEN;
    for (int i = 0, x = b->pen_x; i < DUO_PEN; ++i, ++x)
        if (x >= 0 && x < b->d.w && s[i] >> 24) d[x] = mix(d[x], s[i], (s[i] >> 24) * 129 >> 8);
}

/* Four pixels become seven: a picture of 512 on 896. */
static void stretch_row(uint32_t *d, const uint32_t *s, int n, int w) {
    int x = 0;
#ifdef __ARM_NEON
    if (n * 4 == w * 7) for (; x + 8 <= n; x += 7, s += 4) {
        uint32x4_t p = vld1q_u32(s);
        uint32x4x2_t z = vzipq_u32(p, p);
        vst1q_u32(d + x, z.val[0]); vst1q_u32(d + x + 4, z.val[1]);
    }
    s -= x / 7 * 4;
#else
    (void)w;
#endif
    for (; x < n; ++x) d[x] = s[g_xmap[x]];
}

/* As soft_row(): each source row is stretched once, a screen row over two of them is a mix. */
static void even_row(const band_t *b, int y, uint32_t *line, uint32_t keep[2][MAX_W], int have[2]) {
    unsigned f;
    int sy = ra_area_pos(y, b->d.h, (int)b->h, &f);
    for (int k = sy; k <= sy + (f != 0); ++k) {
        if (have[k & 1] == k) continue;
        ra_area_row(keep[k & 1], b->src + (size_t)k * b->w, b->d.w, (int)b->w);
        if (b->dim) dim_row(keep[k & 1], b->d.w, b->dim);
        have[k & 1] = k;
    }
    if (f) ra_area_mix(line, keep[sy & 1], keep[(sy + 1) & 1], b->d.w, f);
    else memcpy(line, keep[sy & 1], (size_t)b->d.w * 4);
}

static void draw_band(const band_t *b) {
    uint32_t line[MAX_W], fx[MAX_W], cut[MAX_W];
    ra_shader_t sh = ra_fx_cfg()->shader;
    uint32_t keep[2][MAX_W];
    int last_sy = -1, have[2] = {-1, -1};
    int plain = !b->lcd && !b->bezel && (sh == RA_SHADER_SHARP || sh == RA_SHADER_SOFT) && b->d.w == (int)b->w && b->d.h == (int)b->h;
    ra_lcd_lines_t lcd;
    ra_lcd_begin(&lcd);
    for (int y = b->y0; y < b->y1; ++y) {
        int sy = (int)((unsigned)y * b->h / (unsigned)b->d.h);
        if (plain) {
            uint8_t *at = b->base + (size_t)(b->d.y + y) * (size_t)b->stride;
            copy_row((uint32_t *)(void *)at + b->d.x, b->src + (size_t)y * b->w, b->d.w);
            if (g_hud && b->d.y + y < g_hud_rows && g_hud_x1 <= b->fw) hud_row((uint32_t *)(void *)at, b->d.y + y);
            continue;
        }
        if (b->lcd) ra_lcd_row(b->src, b->w, b->h, y, line, &lcd);
        else if (sh == RA_SHADER_SOFT) soft_row(b, y, line, keep, have);
        else if (b->even) even_row(b, y, line, keep, have);
        else if (sy != last_sy) {   /* build each source row once; repeated rows reuse it (fb memory is slow to read) */
            const uint32_t *row = b->src + (size_t)sy * b->w;
            if (sh != RA_SHADER_SHARP) { ra_fx_row(row, fx, b->w, (unsigned)sy, sh); row = fx; }
            stretch_row(line, row, b->d.w, (int)b->w);
            if (b->dim) dim_row(line, b->d.w, b->dim);
            last_sy = sy;
        }
        if (b->dim && (b->lcd || sh == RA_SHADER_SOFT)) dim_row(line, b->d.w, b->dim);
        uint8_t *row = b->base + (size_t)(b->d.y + y) * (size_t)b->stride;
        uint32_t *to = (uint32_t *)row + b->d.x;
        if (b->bezel) {   /* sharp rows are reused: shade a copy */
            uint32_t *shaded = b->lcd ? line : cut;
            if (!b->lcd) memcpy(cut, line, (size_t)b->d.w * 4);
            ra_bezel_shade(shaded, b->d.x, b->d.y + y, b->d.w);
            memcpy(to, shaded, (size_t)b->d.w * 4);
        } else if (b->pen && y >= b->pen_y && y < b->pen_y + DUO_PEN) {
            memcpy(cut, line, (size_t)b->d.w * 4);
            pen_row(b, y, cut);
            memcpy(to, cut, (size_t)b->d.w * 4);
        } else memcpy(to, line, (size_t)b->d.w * 4);
        if (g_hud && b->d.y + y < g_hud_rows && g_hud_x1 <= b->fw) hud_row((uint32_t *)row, b->d.y + y);
    }
}

/* The rows r0 .. r1 - 1 of the page. */
static void draw_job(const job_t *j, int r0, int r1) {
    for (int i = 0; i < j->n; ++i) {
        band_t b = j->b[i];
        if (b.y0 < r0 - b.d.y) b.y0 = r0 - b.d.y;
        if (b.y1 > r1 - b.d.y) b.y1 = r1 - b.d.y;
        if (b.y0 < b.y1) draw_band(&b);
    }
    if (!j->duo) return;
    const band_t *b = &j->b[0];
    int gap = b->d.y + b->d.h;
    for (int y = r0; y < r1; ++y) {
        uint32_t *row = (uint32_t *)(void *)(b->base + (size_t)y * (size_t)b->stride);
        int between = y >= gap && y < gap + DUO_GAP;
        if (between) for (int x = DUO_X; x < DUO_FW; ++x) row[x] = 0xFF000000u;
        int strip = j->strip && y >= j->s0 && y < j->s1;
        if (strip) memcpy(row, j->strip + (size_t)y * DUO_X, DUO_X * 4);
        if (g_hud && y < g_hud_rows && g_hud_x1 <= b->fw && (between || strip)) hud_row(row, y);
    }
}

/* A helper, asleep between pictures; it lives as long as the UI. The copy into framebuffer memory is most of the
 * work after the core. With `later` the helper does all of it, else the caller takes the first half. Two helpers
 * are ready sooner, but together they slow down a core that is at work (one: 3 % more speed in a heavy DS scene). */
static SDL_sem    *g_go;
static job_t       g_job;
static int         g_from, g_to;      /* its rows */
static int         g_helper = -1;    /* -1 = not started yet */
static SDL_mutex  *g_mx;
static SDL_cond   *g_cv;
static unsigned    g_asked, g_done;   /* pictures handed to the helper, and finished */
static Uint64      g_t0, g_took;

static int helper(void *arg) {
    (void)arg;
    for (;;) {
        SDL_SemWait(g_go);
        draw_job(&g_job, g_from, g_to);
        SDL_LockMutex(g_mx);
        g_done = g_asked; g_took = vblank_now_us() - g_t0;
        SDL_CondBroadcast(g_cv);
        SDL_UnlockMutex(g_mx);
    }
    return 0;
}

static int have_helper(void) {
    if (g_helper >= 0) return g_helper;
    g_mx = SDL_CreateMutex(); g_cv = SDL_CreateCond(); g_go = SDL_CreateSemaphore(0);
    SDL_Thread *t = g_mx && g_cv && g_go ? SDL_CreateThread(helper, "gamedraw", NULL) : NULL;
    if (t) SDL_DetachThread(t);
    return g_helper = t != NULL;
}

int  ra_paint_hud(void) { return g_hud != NULL; }
void ra_paint_hud_over(uint8_t *base, int stride, int fh) {
    for (int y = 0; g_hud && y < g_hud_rows && y < fh; ++y) hud_row((uint32_t *)(void *)(base + (size_t)y * (size_t)stride), y);
}
int ra_paint_can_wait(void) { return !g_hud && have_helper(); }

static void wait_for(unsigned n) {
    if (g_helper <= 0) return;
    SDL_LockMutex(g_mx);
    while ((int)(g_done - n) < 0) SDL_CondWait(g_cv, g_mx);
    SDL_UnlockMutex(g_mx);
}
void ra_paint_wait(void) { wait_for(g_asked); }

/* The lowest bit is set: never the address a fence of the gpu has. */
void *ra_paint_fence(void) { return (void *)((uintptr_t)g_asked << 1 | 1u); }
int ra_paint_fence_wait(void *fence) {
    if (!((uintptr_t)fence & 1u)) return 0;
    unsigned n = (unsigned)((uintptr_t)fence >> 1);
    wait_for(n);
    return 1;
}
Uint64 ra_paint_took(void) { return g_took; }

static void maps(int dw, unsigned w) {
    for (int x = 0; x < dw; ++x) {
        unsigned f;
        g_xmap[x] = (int)((unsigned)x * w / (unsigned)dw);
        g_xsoft[x] = soft_pos(x, dw, (int)w, &f);
        g_xf[x] = (uint8_t)f;
    }
}

/* Rows top .. end - 1 of the page, by the helper and, unless it is for later, half of them here. */
static void hand_out(const job_t *j, int top, int end, int later) {
    if (!have_helper()) { draw_job(j, top, end); return; }
    int half = later ? top : top + (end - top) / 2;
    SDL_LockMutex(g_mx);
    ++g_asked; g_t0 = vblank_now_us();
    SDL_UnlockMutex(g_mx);
    g_job = *j; g_from = half; g_to = end;
    SDL_SemPost(g_go);
    if (later) return;
    draw_job(j, top, half);
    ra_paint_wait();
}

void ra_paint(uint8_t *base, int stride, int fw, int fh, const uint32_t *src, unsigned w, unsigned h,
              SDL_Rect d, int bezel, int wipe, int later) {
    ra_paint_wait();
    const ra_fx_cfg_t *fx = ra_fx_cfg();
    if (wipe) {
        for (int y = 0; y < fh; ++y) {
            if (bezel) ra_bezel_row((uint32_t *)(void *)(base + (size_t)y * (size_t)stride), y, fw);
            else memset(base + (size_t)y * (size_t)stride, 0, (size_t)fw * 4);
        }
        maps(d.w, w);
    }
    job_t j = {.n = 1};
    j.b[0] = (band_t){.base = base, .stride = stride, .src = src, .w = w, .h = h, .d = d, .fw = fw, .y0 = 0, .y1 = d.h, .bezel = bezel};
    j.b[0].lcd = ra_lcd_setup(fx->shader, w, h, d.w, d.h);
    if (j.b[0].lcd) ra_lcd_frame(src, w, h, fx->green && (fx->shader == RA_SHADER_DOT || fx->shader == RA_SHADER_GENTLE));
    hand_out(&j, d.y, d.y + d.h, later);
}

void ra_paint_duo(uint8_t *base, int stride, const uint32_t *src, unsigned w, unsigned h, const duo_look_t *l, const uint32_t *strip, int dots, int fresh, int later) {
    ra_paint_wait();
    const ra_fx_cfg_t *fx = ra_fx_cfg();
    if (fresh) maps(DUO_W, w);
    job_t j = {.n = 2, .duo = 1, .strip = strip, .s0 = dots ? DUO_DOTS_Y0 : 0, .s1 = dots ? DUO_DOTS_Y1 : DUO_FH};
    int up = (int)lroundf(l->cam * DUO_WAY), lcd = ra_lcd_setup(fx->shader, w, h / 2, DUO_W, DUO_H);
    if (lcd) ra_lcd_frame(src, w, h / 2, 0);
    for (int i = 0; i < 2; ++i) {
        int dim = (int)(256 * (DUO_PEEK + (1 - DUO_PEEK) * (i ? l->cam : 1 - l->cam)));
        SDL_Rect d = {DUO_X, i * (DUO_H + DUO_GAP) - up, DUO_W, DUO_H};
        j.b[i] = (band_t){.base = base, .stride = stride, .src = src + (size_t)i * w * (h / 2), .w = w, .h = h / 2, .d = d, .fw = DUO_FW, .y0 = 0, .y1 = d.h, .lcd = lcd, .even = fx->shader == RA_SHADER_SHARP, .dim = dim < 255 ? dim : 0};
    }
    if (l->pen) { j.b[1].pen = ra_duo_pen(l->down); j.b[1].pen_x = (int)lroundf(l->px * 3.5f) - DUO_PEN / 2; j.b[1].pen_y = (int)lroundf(l->py * 3.5f) - DUO_PEN / 2; }
    hand_out(&j, 0, DUO_FH, later);
}

/* Without the hud: for the normal path, which draws its own. */
void ra_paint_plain(uint32_t *px, int fw, int fh, const uint32_t *src, unsigned w, unsigned h, SDL_Rect d, int bezel) {
    ra_paint_wait();
    const uint32_t *hud = g_hud;
    g_hud = NULL;
    if (!d.w) {   /* two screens */
        duo_look_t l;
        unsigned all, some;
        ra_duo_look(&l);
        ra_paint_duo((uint8_t *)px, fw * 4, src, w, h, &l, ra_duo_strip(&l, src, w, h, &all, &some), 0, 1, 0);
    } else ra_paint((uint8_t *)px, fw * 4, fw, fh, src, w, h, d, bezel, 1, 0);
    g_hud = hud;
}
