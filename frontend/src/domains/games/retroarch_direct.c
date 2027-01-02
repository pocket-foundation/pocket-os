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
#include "domains/games/retroarch_duo_art.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_lcd.h"
#include "domains/games/retroarch_paint.h"
#include "domains/games/retroarch_hw.h"
#include "domains/games/retroarch_show.h"
#include "core/vblank.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define MAX_W RA_LCD_MAX_W

/* Where the picture goes on a fw x fh screen: the bezel's opening, or all of it. */
static int place(unsigned w, unsigned h, float ar, int fw, int fh, SDL_Rect *d) {
    SDL_Rect o = {0, 0, fw, fh};
    int bezel = ra_bezel_open(fw, fh, &o);
    *d = ra_fx_calc_dst(o.x, o.y, o.w, o.h, w, h, ar, ra_fx_cfg()->aspect);
    return bezel;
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
    if (off < 0 || over || ra_paint_hud() || !g_pic.w || ra_fx_cfg()->shader != RA_SHADER_SOFT) return;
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

static int g_later, g_painted;   /* this turn's picture may wait; it was the cpu's */

/* A console with two screens: the picture holds both, and the page is this large. */
static int duo(unsigned w, unsigned h, int fw, int fh) { return ra_duo_on() && w * 3 == h * 2 && fw == DUO_FW && fh == DUO_FH; }

#define DUO_PAGES 8   /* more than the panel has in turn (fbdev.c: 5) */
#define DOTS_US 66000   /* the dots of the strip follow the picture 15 times a second: enough for them, and nearly free */
#define STILL_US 150000   /* no new picture for so long: an extra one of ours takes nobody's turn (at 60 a second it did: 73 % speed) */
static Uint64 g_dots_at, g_pic_at;
static int    g_dots_late;   /* they are behind the picture that is shown */

int retroarch_duo_turn(void) {
    static Uint64 last;
    static int was[5];
    Uint64 now = vblank_now_us();
    ra_duo_step(last && now - last < 200000 ? (double)(now - last) / 1e6 : 1 / 60.0);
    last = now;
    duo_look_t l;
    ra_duo_look(&l);
    int is[5] = {(int)(l.cam * DUO_WAY * 2), l.pen, l.pen ? (int)(l.px * 3.5f) : 0, l.pen ? (int)(l.py * 3.5f) : 0, l.down * 32 + l.key * 16 + l.say};
    int moved = memcmp(is, was, sizeof(is)) != 0;
    memcpy(was, is, sizeof(is));
    return moved || (g_dots_late && now - g_pic_at >= STILL_US);   /* a picture that stays: they catch up once */
}

static void draw_duo(void *mem, int stride, const uint32_t *src, unsigned w, unsigned h, int fresh, int later) {
    /* What each page's strip holds. Not "the next few pages": a page that is only used in a heavy moment comes up long
     * after the strip changed, and the words in it blinked. */
    static struct { const void *mem; unsigned all, some; } page[DUO_PAGES];
    static int spare;
    duo_look_t l;
    unsigned all, some;
    Uint64 now = vblank_now_us();
    int due = fresh || now - g_dots_at >= DOTS_US;
    if (due) g_dots_at = now;
    g_dots_late = !due;
    g_pic_at = now;
    ra_paint_wait();   /* it may still be copying the strip */
    ra_duo_look(&l);
    const uint32_t *strip = ra_duo_strip(&l, due ? src : NULL, w, h, &all, &some);
    int at = 0;
    while (at < DUO_PAGES && page[at].mem != mem) ++at;
    int known = at < DUO_PAGES;
    if (!known) { at = spare; spare = (spare + 1) % DUO_PAGES; }
    int whole = fresh || !known || page[at].all != all || ra_paint_hud();
    ra_paint_duo(mem, stride, src, w, h, &l, whole || page[at].some != some ? strip : NULL, !whole, fresh, later);
    page[at].mem = mem; page[at].all = all; page[at].some = some;
}

int retroarch_direct_draw(void *mem, int stride, int fw, int fh, int full, int force) {
    static unsigned lw, lh;
    static SDL_Rect ld;
    static int lb;
    unsigned w, h; float ar; int dirty;
    const uint32_t *src = retroarch_frame(&w, &h, &ar, &dirty);
    if (!mem || !src || fw <= 0 || fh <= 0 || fw > MAX_W || w > MAX_W) return 0;
    SDL_Rect d = {0, 0, 0, 0};
    int two = duo(w, h, fw, fh), bezel = two ? 0 : place(w, h, ar, fw, fh, &d);
    if (!two && !fits(d, fw, fh)) return 0;
    if (two && retroarch_duo_turn()) dirty = 1;
    int geom = w != lw || h != lh || bezel != lb || g_small.last || memcmp(&d, &ld, sizeof(d)) != 0;
    g_small.w = g_small.last = 0;
    if (!dirty && !full && !geom && !force) return 1;   /* nothing new: the page on screen already shows it */
    Uint64 t0 = vblank_now_us();
    int wipe = full || geom, later = g_later && !force && !wipe && ra_paint_can_wait();
    if (two) draw_duo(mem, stride, src, w, h, wipe, later);
    else ra_paint(mem, stride, fw, fh, src, w, h, d, bezel, wipe, later);
    lw = w; lh = h; ld = d; lb = bezel;
    g_painted = 1;
    Uint64 us = vblank_now_us() - t0;
    retroarch_draw_cost(us, later ? ra_paint_took() : us);
    return geom ? 3 : 2;   /* a stale page is only this one: 3 for it would wipe both pages for ever */
}

/* A heavy game drawn by the cpu: its picture is copied while the core goes on, and waits in the queue of pages. */
int retroarch_direct_later(void) { return g_later = retroarch_heavy() && ra_paint_can_wait(); }
void *retroarch_direct_fence(void) { return g_painted ? ra_paint_fence() : ra_show_fence(); }
void retroarch_direct_wait(void *fence) { if (!ra_paint_fence_wait(fence)) ra_show_wait(fence); }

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
        g_painted = 0;
        retroarch_draw_cost(vblank_now_us() - t0, 0);
        return geom ? 3 : 2;
    }
    if (full || geom || ra_paint_hud())
        for (int y = 0; y < fh; ++y)
            if (y < d.y || y >= d.y + d.h) memset(base + (size_t)y * (size_t)stride, 0, (size_t)fw * 4);
    if (ra_show_draw(stride, fw, d, ra_fx_cfg()->shader == RA_SHADER_SOFT) != 0) return 0;
    if (ra_paint_hud() || force) ra_show_wait(ra_show_fence());   /* the caller lays its hud over the page too */
    ra_paint_hud_over(base, stride, fh);
    ld = d; g_small.last = 0;
    g_painted = 0;
    Uint64 us = vblank_now_us() - t0;
    retroarch_draw_cost(us, us);
    return geom ? 3 : 2;
}

/* The same picture for the normal path (desktop, pause drawer): a fw x fh image. */
int retroarch_paint(uint32_t *px, int fw, int fh) {
    unsigned w, h; float ar;
    const uint32_t *src = retroarch_peek_frame(&w, &h, &ar);
    SDL_Rect d = {0, 0, 0, 0};
    if (!src || !px || fw > MAX_W || w > MAX_W) return 0;
    int two = duo(w, h, fw, fh), bezel = two ? 0 : place(w, h, ar, fw, fh, &d);
    if (!two && !fits(d, fw, fh)) return 0;
    ra_paint_plain(px, fw, fh, src, w, h, d, bezel);
    return 1;
}
