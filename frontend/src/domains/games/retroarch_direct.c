/* SPDX-License-Identifier: AGPL-3.0-only */
/* Gameplay fast path for the handheld's /dev/fb0 (no GPU, software SDL):
 * instead of clearing a 1024x768 surface, stretching through the SDL
 * software renderer and then copying 3 MB to the framebuffer every UI frame,
 * scale the core's frame straight into framebuffer memory (nearest neighbour,
 * or linear for the "soft" picture), once per new frame. Borders are cleared only when the geometry
 * changes or the page was last drawn by the normal path. mem is always the
 * hidden page of the double-buffered framebuffer (fbdev_direct_begin), never
 * the one on screen, so a frame is shown whole at a vblank (no tearing). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_bezel.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_lcd.h"
#include "domains/games/retroarch_hw.h"
#include "domains/games/retroarch_show.h"
#include "core/vblank.h"

#include <stdint.h>
#include <stdlib.h>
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

/* One band of the picture. Two threads share it (the UI thread and one helper): the copy
 * into framebuffer memory is most of the work after the core, and other cores are idle. */
typedef struct {
    uint8_t *base; int stride;
    const uint32_t *src; unsigned w, h;
    SDL_Rect d;
    int fw, y0, y1;
    int lcd, bezel;   /* a handheld screen look; the bezel's shadow falls on the picture */
} band_t;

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

static void draw_band(const band_t *b) {
    uint32_t line[MAX_W], fx[MAX_W], cut[MAX_W];
    ra_shader_t sh = ra_fx_cfg()->shader;
    uint32_t keep[2][MAX_W];
    int last_sy = -1, have[2] = {-1, -1};
    ra_lcd_lines_t lcd;
    ra_lcd_begin(&lcd);
    for (int y = b->y0; y < b->y1; ++y) {
        int sy = (int)((unsigned)y * b->h / (unsigned)b->d.h);
        if (b->lcd) ra_lcd_row(b->src, b->w, b->h, y, line, &lcd);
        else if (sh == RA_SHADER_SOFT) soft_row(b, y, line, keep, have);
        else if (sy != last_sy) {   /* build each source row once; repeated rows reuse it (fb memory is slow to read) */
            const uint32_t *row = b->src + (size_t)sy * b->w;
            if (sh != RA_SHADER_SHARP) { ra_fx_row(row, fx, b->w, (unsigned)sy, sh); row = fx; }
            for (int x = 0; x < b->d.w; ++x) line[x] = row[g_xmap[x]];
            last_sy = sy;
        }
        uint8_t *row = b->base + (size_t)(b->d.y + y) * (size_t)b->stride;
        uint32_t *to = (uint32_t *)row + b->d.x;
        if (b->bezel) {   /* sharp rows are reused: shade a copy */
            uint32_t *shaded = b->lcd ? line : cut;
            if (!b->lcd) memcpy(cut, line, (size_t)b->d.w * 4);
            ra_bezel_shade(shaded, b->d.x, b->d.y + y, b->d.w);
            memcpy(to, shaded, (size_t)b->d.w * 4);
        } else memcpy(to, line, (size_t)b->d.w * 4);
        if (g_hud && b->d.y + y < g_hud_rows && g_hud_x1 <= b->fw) hud_row((uint32_t *)row, b->d.y + y);
    }
}

static SDL_sem *g_go, *g_done;   /* the helper sleeps on g_go; it lives as long as the UI */
static band_t   g_help;
static int      g_helper = -1;   /* -1 = not started yet, 0 = could not */

static int helper(void *arg) {
    (void)arg;
    for (;;) { SDL_SemWait(g_go); draw_band(&g_help); SDL_SemPost(g_done); }
    return 0;
}

static int helper_ready(void) {
    if (g_helper >= 0) return g_helper;
    g_helper = 0;
    g_go = SDL_CreateSemaphore(0); g_done = SDL_CreateSemaphore(0);
    SDL_Thread *t = g_go && g_done ? SDL_CreateThread(helper, "gamedraw", NULL) : NULL;
    if (t) { SDL_DetachThread(t); g_helper = 1; }
    return g_helper;
}

/* Where the picture goes on a fw x fh screen: the bezel's opening, or all of it. */
static int place(unsigned w, unsigned h, float ar, int fw, int fh, SDL_Rect *d) {
    SDL_Rect o = {0, 0, fw, fh};
    int bezel = ra_bezel_open(fw, fh, &o);
    *d = ra_fx_calc_dst(o.x, o.y, o.w, o.h, w, h, ar, ra_fx_cfg()->aspect);
    return bezel;
}

/* The whole picture into mem. wipe: also what lies around it, and the maps. */
static void paint(uint8_t *base, int stride, int fw, int fh, const uint32_t *src, unsigned w, unsigned h,
                  SDL_Rect d, int bezel, int wipe) {
    const ra_fx_cfg_t *fx = ra_fx_cfg();
    if (wipe) {
        for (int y = 0; y < fh; ++y) {
            if (bezel) ra_bezel_row((uint32_t *)(void *)(base + (size_t)y * (size_t)stride), y, fw);
            else memset(base + (size_t)y * (size_t)stride, 0, (size_t)fw * 4);
        }
        for (int x = 0; x < d.w; ++x) {
            unsigned f;
            g_xmap[x] = (int)((unsigned)x * w / (unsigned)d.w);
            g_xsoft[x] = soft_pos(x, d.w, (int)w, &f);
            g_xf[x] = (uint8_t)f;
        }
    }
    band_t b = {.base = base, .stride = stride, .src = src, .w = w, .h = h, .d = d, .fw = fw, .y0 = 0, .y1 = d.h, .bezel = bezel};
    b.lcd = ra_lcd_setup(fx->shader, w, h, d.w, d.h);
    if (b.lcd) ra_lcd_frame(src, w, h, fx->green && (fx->shader == RA_SHADER_DOT || fx->shader == RA_SHADER_GENTLE));
    if (helper_ready()) {
        g_help = b;
        g_help.y0 = b.y1 = d.h / 2;
        SDL_SemPost(g_go);
        draw_band(&b);
        SDL_SemWait(g_done);
    } else draw_band(&b);
}

static int fits(SDL_Rect d, int fw, int fh) { return d.w > 0 && d.h > 0 && d.x >= 0 && d.y >= 0 && d.x + d.w <= fw && d.y + d.h <= fh; }

/* The soft look of a gpu core costs no pass of its own: the core draws straight into the page. That is then as
 * wide as the core's picture (480 x 360 for the PSP), and the display engine enlarges it to the panel.
 * w = 0: this turn's page is a normal one; last = the one before was not; turn = turned over into the page. */
static struct { int w, h, rows, top, last, turn; } g_small;
static struct { unsigned w, h; float ar; } g_pic;   /* the gpu's last picture */

void retroarch_direct_aim(void *mem, long off, int stride, int fw, int fh, int over, int full) {
    ra_show_target(off);
    g_small.w = 0;
    if (off < 0 || over || g_hud || !g_pic.w || ra_fx_cfg()->shader != RA_SHADER_SOFT) return;
    SDL_Rect d;
    place(g_pic.w, g_pic.h, g_pic.ar, fw, fh, &d);
    int w = (int)g_pic.w, h = (int)g_pic.h, rows = w * fh / fw, top = (rows - h) / 2;
    if (d.x || d.w != fw || rows * fw != w * fh || rows < h || abs(h * fw / w - d.h) > 2) return;
    /* A picture that is bottom up (N64) can't be drawn there: turned over at its own size, a quarter of the pixels. */
    g_small.turn = !ra_hw_top_down();
    if (!g_small.turn && !ra_show_into(off + (long)top * stride, w, h, stride)) return;
    g_small.w = w; g_small.h = h; g_small.rows = rows; g_small.top = top;
    /* A core hands over pictures it never drew while it still loads (PPSSPP): black then, not what the page held. */
    for (int y = 0; full && y < rows; ++y) memset((uint8_t *)mem + (size_t)y * (size_t)stride, 0, (size_t)w * 4);
}
void retroarch_direct_left(void) {
    unsigned w, h; float ar;
    if (g_small.last) retroarch_peek_frame(&w, &h, &ar);   /* it comes over to us, if it is not here yet */
}
void retroarch_direct_view(int *w, int *h) { *w = g_small.w; *h = g_small.w ? g_small.rows : 0; }

int retroarch_direct_draw(void *mem, int stride, int fw, int fh, int full, int force) {
    static unsigned lw, lh;
    static SDL_Rect ld;
    static int lb;
    unsigned w, h; float ar; int dirty;
    const uint32_t *src = retroarch_frame(&w, &h, &ar, &dirty);
    if (!mem || !src || fw <= 0 || fh <= 0 || fw > MAX_W || w > MAX_W) return 0;
    SDL_Rect d;
    int bezel = place(w, h, ar, fw, fh, &d);
    if (!fits(d, fw, fh)) return 0;
    int geom = w != lw || h != lh || bezel != lb || g_small.last || memcmp(&d, &ld, sizeof(d)) != 0;
    g_small.w = g_small.last = 0;
    if (!dirty && !full && !geom && !force) return 1;   /* nothing new: the page on screen already shows it */
    Uint64 t0 = vblank_now_us();
    paint(mem, stride, fw, fh, src, w, h, d, bezel, full || geom);
    lw = w; lh = h; ld = d; lb = bezel;
    retroarch_draw_cost(vblank_now_us() - t0);
    return geom ? 3 : 2;   /* a stale page is only this one: 3 for it would wipe both pages for ever */
}

int retroarch_direct_gpu(int fw, int fh) {
    SDL_Rect o;
    ra_shader_t s = ra_fx_cfg()->shader;
    return (s == RA_SHADER_SHARP || s == RA_SHADER_SOFT) && retroarch_gpu_ok() && !ra_bezel_open(fw, fh, &o);
}

/* The same without the cpu. Only the band above and below the picture is wiped here, and
 * a hud waits for the gpu: it goes over the picture. */
int retroarch_direct_draw_gpu(void *mem, int stride, int fw, int fh, int full, int force) {
    static SDL_Rect ld;
    unsigned w, h; float ar; int dirty;
    if (!retroarch_gpu_frame(&w, &h, &ar, &dirty)) return 0;
    g_pic.w = w; g_pic.h = h; g_pic.ar = ar;
    SDL_Rect d;
    place(w, h, ar, fw, fh, &d);
    if (!fits(d, fw, fh)) return 0;
    int small = g_small.w != 0, geom = memcmp(&d, &ld, sizeof(d)) != 0 || small != g_small.last;
    if (!dirty && ((!full && !geom && !force) || (small && g_small.last))) return 1;
    Uint64 t0 = vblank_now_us();
    uint8_t *base = mem;
    if (small) {   /* already drawn, unless the core repeats its last picture: that one is in another page */
        SDL_Rect at = {0, g_small.top, g_small.w, g_small.h};
        if (!dirty || (int)w != g_small.w || (int)h != g_small.h) return 0;
        if ((g_small.turn ? ra_show_draw(stride, g_small.w, at, 0) : ra_show_drawn()) != 0) return 0;
        for (int y = 0; (full || geom) && y < g_small.rows; ++y)
            if (y < g_small.top || y >= g_small.top + g_small.h) memset(base + (size_t)y * (size_t)stride, 0, (size_t)g_small.w * 4);
        ld = d; g_small.last = 1;
        retroarch_draw_cost(vblank_now_us() - t0);
        return geom ? 3 : 2;
    }
    if (full || geom || g_hud)
        for (int y = 0; y < fh; ++y)
            if (y < d.y || y >= d.y + d.h) memset(base + (size_t)y * (size_t)stride, 0, (size_t)fw * 4);
    if (ra_show_draw(stride, fw, d, ra_fx_cfg()->shader == RA_SHADER_SOFT) != 0) return 0;
    if (g_hud || force) ra_show_wait(ra_show_fence());   /* the caller lays its hud over the page too */
    if (g_hud)
        for (int y = 0; y < g_hud_rows && y < fh; ++y) hud_row((uint32_t *)(void *)(base + (size_t)y * (size_t)stride), y);
    ld = d; g_small.last = 0;
    retroarch_draw_cost(vblank_now_us() - t0);
    return geom ? 3 : 2;
}

/* The same picture for the normal path (desktop, pause drawer): a fw x fh image. */
int retroarch_paint(uint32_t *px, int fw, int fh) {
    unsigned w, h; float ar;
    const uint32_t *src = retroarch_peek_frame(&w, &h, &ar);
    SDL_Rect d;
    if (!src || !px || fw > MAX_W || w > MAX_W) return 0;
    int bezel = place(w, h, ar, fw, fh, &d);
    if (!fits(d, fw, fh)) return 0;
    const uint32_t *hud = g_hud;
    g_hud = NULL;
    paint((uint8_t *)px, fw * 4, fw, fh, src, w, h, d, bezel, 1);
    g_hud = hud;
    return 1;
}
