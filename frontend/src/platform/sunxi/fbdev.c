/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "platform/fbdev.h"
#include "platform/platform.h"
#include "platform/fbdev_hud.h"
#include "platform/sunxi/fbdev_pan.h"
#include "core/prof.h"
#include "core/vblank.h"

#include <fcntl.h>
#ifdef __linux__
#include <linux/fb.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

int fbdev_open(fbdev_t *fb) {
    memset(fb, 0, sizeof(*fb));
#ifndef __linux__
    fb->fd = -1;
    return -1;   /* desktop preview (macOS): SDL window only */
#else
    fb->fd = open(PLAT_FB, O_RDWR);
    if (fb->fd < 0) return -1;
    struct fb_var_screeninfo vi;
    struct fb_fix_screeninfo fi;
    if (ioctl(fb->fd, FBIOGET_VSCREENINFO, &vi) < 0 || ioctl(fb->fd, FBIOGET_FSCREENINFO, &fi) < 0) {
        close(fb->fd); fb->fd = -1; return -1;
    }
    /* A GLES port that page-flipped can leave yoffset at 768: pan back to page 0 or the UI
     * would blit into the hidden page and look frozen (docs/portmaster-integration.md). */
    if (vi.yoffset != 0 || vi.xoffset != 0) {
        vi.xoffset = 0; vi.yoffset = 0;
        if (ioctl(fb->fd, FBIOPAN_DISPLAY, &vi) < 0) ioctl(fb->fd, FBIOPUT_VSCREENINFO, &vi);
    }
    fb->mem = mmap(NULL, fi.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb->fd, 0);
    if (fb->mem == MAP_FAILED) { fb->mem = NULL; close(fb->fd); fb->fd = -1; return -1; }
    fb->len = fi.smem_len; fb->w = (int)vi.xres; fb->h = (int)vi.yres; fb->stride = (int)fi.line_length;
    fbhud_open(fb->mem, fb->stride, (int)(fb->len / (size_t)fb->stride), fi.smem_start);
    fprintf(stderr, "[PocketOS] fbdev /dev/fb0 %dx%d %dbpp stride=%d\n", fb->w, fb->h, vi.bits_per_pixel, fb->stride);
    return 0;
#endif
}

void fbdev_blit(const fbdev_t *fb, SDL_Surface *surf) {
    if (!fb->mem || !surf) return;
    int cw = (surf->w < fb->w) ? surf->w : fb->w;
    int ch = (surf->h < fb->h) ? surf->h : fb->h;
    for (int y = 0; y < ch; ++y)
        memcpy((Uint8 *)fb->mem + (size_t)y * (size_t)fb->stride, (const Uint8 *)surf->pixels + (size_t)y * (size_t)surf->pitch, (size_t)cw * 4);
}


#define TILE_W 64
#define TILE_H 16

/* Tear-free output: the panel has a 1024x16384 virtual framebuffer, and on this
 * driver FBIOPAN_DISPLAY returns at the next vblank (FBIO_WAITFORVSYNC is a no-op).
 * So frames are written into the hidden page and then panned to: the page being
 * scanned out is never written. A shadow copy of the last frame (in cached RAM)
 * finds the changed 64x16 tiles; only they reach the slow framebuffer.
 * The pan runs on a small thread: the UI renders the next frame while the pan
 * waits for the vblank, and only the next blit waits for it (it writes the page
 * that is on screen until then). A synchronous pan made every frame that took
 * a little over 16.7 ms (render + blit) wait for the vblank after: 30 fps, and
 * video at 24 fps judders on a 30 fps loop.
 *
 * Buffer protocol (both writers: fbdev_blit_dirty and the gameplay fast path,
 * fbdev_direct_*; docs/brick-pro-hardware.md "Display"):
 *   1. pan_wait(): the pan requested after the last write has landed, so
 *      fbpan_front() is the page on screen and the other page is free.
 *   2. write that hidden page only;
 *   3. fbpan_queue(hidden): the thread's FBIOPAN_DISPLAY returns at the vblank
 *      that shows it; until then that page counts as "on screen" (step 1 of
 *      the next frame waits for it), so frame N+1 never lands in a page that
 *      is still waiting to be shown or being scanned out.
 * More pages are used while the gpu draws the frames itself (ahead): then one frame may wait
 * for its vblank while the next is made (three when the game is late), and the pan thread first
 * waits for the gpu.
 * Each page remembers what it holds (g_valid: a UI frame, g_dvalid: a game
 * frame with its borders), because it is one frame behind the other. */
static Uint8 *g_shadow[1];     /* the last frame blitted, tightly packed (fbdev_blit_dirty) */
static int    g_shadow_w, g_shadow_h, g_valid[2];
static int    g_page_h;        /* rows per page (pan offset) */
#define PAGES (FBPAN_QUEUE + 1)
static int    g_dvalid[PAGES], g_dpage;   /* fast path: page holds a game frame + borders; page being written */
static int    g_dbl = -1;      /* -1 = not decided yet */
static int    g_sent;          /* the fast path handed a frame over since it last began one */

/* Wait for all pans. */
static void pan_wait(void) { fbpan_wait(0); }

static int hidden_page(void) { return g_dbl == 1 ? fbpan_front() == 0 : 0; }

void fbdev_flush(void) { pan_wait(); }

void *fbdev_front(const fbdev_t *fb) {
    if (!fb->mem || g_dbl < 0) return NULL;
    pan_wait();
    return (Uint8 *)fb->mem + (g_dbl == 1 ? (size_t)fbpan_front() * (size_t)g_page_h * (size_t)fb->stride : 0);
}

static void decide(const fbdev_t *fb, int ch) {
    if (g_dbl >= 0) return;
    g_dbl = 0;
    g_page_h = ch;
#ifdef __linux__
    if (fbpan_open(fb->fd, ch) >= (unsigned)(2 * ch) &&
        fb->len >= (size_t)fb->stride * (size_t)(2 * ch) && !getenv("POCKETOS_FB_SINGLE"))
        g_dbl = 1;
    if (g_dbl == 1 && !getenv("POCKETOS_FB_SYNC_PAN")) fbpan_thread();
    fprintf(stderr, "[PocketOS] fbdev %s\n", g_dbl ? (fbpan_threaded() ? "double buffered (pan at vblank, async)" : "double buffered (pan at vblank)") : "single buffer");
#else
    (void)fb; (void)ch;
#endif
}

/* Something else owns the panel (boot animation hand-over): show page 0 and
 * rewrite everything on the next blit. */
void fbdev_invalidate(void) {
    pan_wait();
    g_valid[0] = g_valid[1] = 0;
    fbdev_direct_reset();
    if (g_dbl == 1 && fbpan_front() != 0) { fbpan_queue(0, 0, 0, NULL, NULL); pan_wait(); }
}

static Uint64 g_begun;   /* the last frame of the fast path started */

/* A frame of the last minute took longer than a vblank, here or on the gpu (not seconds: a pause). Not only the last one: at the
 * limit fast and slow frames take turns, and a wait after a fast one is time the slow ones need. Giving the page
 * back costs a picture: with one second Perfect Dark lost two or three each time the view turned past a heavy side,
 * with ten still one now and then. */
static int behind(void) {
    static Uint64 late;
    Uint64 now = vblank_now_us(), took = now - g_begun;
    if ((took > 16700 && took < 200000) || fbpan_gpu_late()) late = now;
    return late && now - late < 60000000;
}

/* Gameplay fast path: same protocol as the dirty blit (see the top). */
void *fbdev_direct_begin(const fbdev_t *fb, int h, int *stale, int ahead) {
    if (!fb->mem || h <= 0 || h > fb->h || fb->len < (size_t)fb->stride * (size_t)h) return NULL;
    decide(fb, h);
    if (g_page_h != h) return NULL;
    Uint64 t0 = prof_on() ? prof_us() : 0;
    if (!fbpan_threaded() || fb->len < (size_t)fb->stride * (size_t)(PAGES * h)) ahead = 0;
    /* The last frame's pan (ahead: the one before) has landed: this page is free. While frames take longer
     * than a vblank there are two pages more: the gpu's end and the vblank fall as they like, and a game that
     * is late must not wait for them as well. The second one carries a game whose average just fits over its
     * heavy moments (Perfect Dark, turning: 5 to 15 late pictures of 1000 without it, 2 to 5 with it). */
    int page = fbpan_wait(ahead ? 1 + 2 * behind() : 0);
    vblank_frame_begin(ahead && g_sent);   /* paced game, nothing shown last frame: the next vblank (core/vblank.h) */
    g_begun = vblank_now_us();
    g_sent = 0;
    if (t0) prof_add("vsync", prof_us() - t0);
    g_dpage = ahead ? page : hidden_page();
    if (stale) *stale = !g_dvalid[g_dpage];
    return (Uint8 *)fb->mem + (size_t)g_dpage * (size_t)h * (size_t)fb->stride;
}

void fbdev_direct_present(int relayout, int w, int h, void (*ready)(void *), void *arg) {
    if (relayout) fbdev_direct_reset();   /* the other pages have the old borders */
    g_dvalid[g_dpage] = 1;
    g_sent = 1;
    g_valid[0] = g_valid[1] = 0;   /* the next UI blit rewrites the whole page */
    if (g_dbl == 1) fbpan_queue(g_dpage, w, h, ready, arg);   /* lands at the next vblank */
    else if (ready) ready(arg);
}

void fbdev_direct_reset(void) { memset(g_dvalid, 0, sizeof(g_dvalid)); }

/* Which pixels reach the framebuffer: the renderer's damage (the rect it drew
 * this frame, or the whole frame) plus, per page, the tiles that page still
 * lacks: a page that goes back on screen gets this frame's damage plus what
 * the other page received while it was hidden. No compare: comparing the
 * frame with a shadow copy cost 5-8 ms a frame, more than copying it all.
 * POCKETOS_FB_FULLCHECK=1 (dev) keeps the old path: compare 64x16 tiles with a
 * shadow of the last frame and write only the changed ones. */
static Uint8 *g_pend[2], *g_dirty;   /* per-tile flags */
static int    g_tx, g_ty;            /* tiles across, down */
static int    g_fullcheck = -1;

static int tiles_alloc(int cw, int ch) {
    free(g_shadow[0]); free(g_pend[0]); free(g_pend[1]); free(g_dirty);
    g_tx = (cw + TILE_W - 1) / TILE_W; g_ty = (ch + TILE_H - 1) / TILE_H;
    size_t n = (size_t)g_tx * (size_t)g_ty;
    g_shadow[0] = g_fullcheck ? malloc((size_t)cw * (size_t)ch * 4) : NULL;
    g_pend[0] = calloc(n, 1); g_pend[1] = calloc(n, 1); g_dirty = calloc(n, 1);
    g_shadow_w = cw; g_shadow_h = ch; g_valid[0] = g_valid[1] = 0;
    if ((g_shadow[0] || !g_fullcheck) && g_pend[0] && g_pend[1] && g_dirty) return 0;
    free(g_shadow[0]); free(g_pend[0]); free(g_pend[1]); free(g_dirty);
    g_shadow[0] = g_pend[0] = g_pend[1] = g_dirty = NULL;
    g_shadow_w = 0;
    return -1;
}

/* Copy the tiles flagged in g_dirty or pend (runs of tiles: one memcpy per
 * pixel row and run); update the shadow for g_dirty tiles if there is one. */
static int copy_tiles(const fbdev_t *fb, SDL_Surface *surf, int cw, int ch, int page, int front, int all) {
    const Uint8 *src = (const Uint8 *)surf->pixels;
    const size_t sp = (size_t)surf->pitch, sh_pitch = (size_t)cw * 4;
    Uint8 *dst = (Uint8 *)fb->mem + (size_t)page * (size_t)ch * (size_t)fb->stride, *shadow = g_shadow[0];
    Uint8 *pend = g_pend[page], *other = g_dbl == 1 ? g_pend[front] : NULL;
    int written = 0;
    for (int j = 0, ty = 0; j < g_ty; ++j, ty += TILE_H) {
        int th = (ty + TILE_H <= ch) ? TILE_H : ch - ty;
        for (int i = 0; i < g_tx;) {
            int k = j * g_tx + i;
            if (!all && !g_dirty[k] && !pend[k]) { ++i; continue; }
            int i1 = i;   /* a run of tiles to write; the shadow only where the frame changed */
            int d = g_dirty[k];
            while (i1 < g_tx && (all || g_dirty[j * g_tx + i1] || pend[j * g_tx + i1]) && g_dirty[j * g_tx + i1] == d) ++i1;
            size_t off = (size_t)i * TILE_W * 4, x1 = (size_t)i1 * TILE_W;
            size_t bytes = (x1 > (size_t)cw ? (size_t)cw : x1) * 4 - off;
            for (int y = ty; y < ty + th; ++y) {
                const Uint8 *row = src + (size_t)y * sp + off;
                memcpy(dst + (size_t)y * (size_t)fb->stride + off, row, bytes);
                if (d && shadow) memcpy(shadow + (size_t)y * sh_pitch + off, row, bytes);
            }
            for (int t = i; t < i1; ++t) {
                pend[j * g_tx + t] = 0;
                if (other && d) other[j * g_tx + t] = 1;   /* the page going off screen lacks it */
            }
            written += i1 - i;
            i = i1;
        }
    }
    return written;
}

/* Old path (POCKETOS_FB_FULLCHECK=1): this frame vs the last one, per tile. */
static int diff_tiles(SDL_Surface *surf, int cw, int ch) {
    const Uint8 *src = (const Uint8 *)surf->pixels, *shadow = g_shadow[0];
    const size_t sp = (size_t)surf->pitch, sh_pitch = (size_t)cw * 4;
    const int known = g_valid[0] || g_valid[1];   /* the shadow holds the last frame */
    int changed = 0;
    for (int j = 0, ty = 0; j < g_ty; ++j, ty += TILE_H) {
        int th = (ty + TILE_H <= ch) ? TILE_H : ch - ty;
        for (int i = 0, tx = 0; i < g_tx; ++i, tx += TILE_W) {
            size_t bytes = (size_t)((tx + TILE_W <= cw) ? TILE_W : cw - tx) * 4, off = (size_t)tx * 4;
            int d = !known;
            for (int y = ty; y < ty + th && !d; ++y)
                d = memcmp(src + (size_t)y * sp + off, shadow + (size_t)y * sh_pitch + off, bytes) != 0;
            g_dirty[j * g_tx + i] = (Uint8)d;
            changed |= d;
        }
    }
    return changed;
}

/* The tiles the damage rects touch (NULL, or one rect covering it all = the whole frame). */
static int mark_damage(const SDL_Rect *dmg, int n, int cw, int ch) {
    if (!dmg || n <= 0) return 1;
    memset(g_dirty, 0, (size_t)g_tx * (size_t)g_ty);
    for (int k = 0; k < n; ++k) {
        int x0 = dmg[k].x < 0 ? 0 : dmg[k].x, y0 = dmg[k].y < 0 ? 0 : dmg[k].y;
        int x1 = dmg[k].x + dmg[k].w > cw ? cw : dmg[k].x + dmg[k].w, y1 = dmg[k].y + dmg[k].h > ch ? ch : dmg[k].y + dmg[k].h;
        if (x0 == 0 && y0 == 0 && x1 >= cw && y1 >= ch) return 1;
        if (x1 <= x0 || y1 <= y0) continue;
        for (int j = y0 / TILE_H; j <= (y1 - 1) / TILE_H; ++j)
            memset(g_dirty + j * g_tx + x0 / TILE_W, 1, (size_t)((x1 - 1) / TILE_W - x0 / TILE_W + 1));
    }
    return 0;
}

/* POCKETOS_FB_VERIFY=1 (dev): after each write, the page about to be shown
 * must equal the whole frame; logs the tiles that do not (stale damage). */
static void verify(const fbdev_t *fb, SDL_Surface *surf, int cw, int ch, int page, const SDL_Rect *dmg) {
    static int on = -1;
    if (on < 0) on = getenv("POCKETOS_FB_VERIFY") != NULL;
    if (!on) return;
    const Uint8 *src = (const Uint8 *)surf->pixels, *dst = (const Uint8 *)fb->mem + (size_t)page * (size_t)ch * (size_t)fb->stride;
    int bad = 0, bx = -1, by = -1;
    for (int y = 0; y < ch; ++y)
        for (int tx = 0; tx < cw; tx += TILE_W) {
            size_t n = (size_t)((tx + TILE_W <= cw) ? TILE_W : cw - tx) * 4, off = (size_t)tx * 4;
            if (memcmp(src + (size_t)y * (size_t)surf->pitch + off, dst + (size_t)y * (size_t)fb->stride + off, n)) {
                ++bad; if (bx < 0) { bx = tx; by = y; }
            }
        }
    static int partial;
    if (dmg && ++partial % 20 == 0) fprintf(stderr, "[fbdev] verify: %d partial frames checked\n", partial);
    if (bad) fprintf(stderr, "[fbdev] verify: %d stale tile rows on page %d (first %d,%d), damage %s %d,%d %dx%d\n", bad, page, bx, by,
                     dmg ? "rect" : "full", dmg ? dmg->x : 0, dmg ? dmg->y : 0, dmg ? dmg->w : cw, dmg ? dmg->h : ch);
}

int fbdev_blit_dirty(const fbdev_t *fb, SDL_Surface *surf, const SDL_Rect *dmg, int n) {
    if (!fb->mem || !surf) return 0;
    int cw = (surf->w < fb->w) ? surf->w : fb->w;
    int ch = (surf->h < fb->h) ? surf->h : fb->h;
    if (g_fullcheck < 0) g_fullcheck = getenv("POCKETOS_FB_FULLCHECK") != NULL;
    if ((!g_pend[0] || g_shadow_w != cw || g_shadow_h != ch) && tiles_alloc(cw, ch) != 0) {
        fbdev_blit(fb, surf); return -1;
    }
    decide(fb, ch);
    Uint64 t0 = prof_on() ? prof_us() : 0;
    pan_wait();   /* the previous frame's pan: until it lands, the other page is on screen */
    vblank_frame_begin(0);
    if (t0) { Uint64 t = prof_us(); prof_add("vsync", t - t0); t0 = t; }
    const int page = hidden_page(), front = g_dbl == 1 ? !page : 0;   /* the other one of the ui's two */
    int all = !g_valid[page], written;
    if (g_fullcheck) {
        int changed = diff_tiles(surf, cw, ch);
        if (t0) { Uint64 t = prof_us(); prof_add("fbdiff", t - t0); t0 = t; }
        if (!changed && g_valid[front]) { if (t0) prof_add("blit", prof_us() - t0); return 0; }   /* same frame */
        written = copy_tiles(fb, surf, cw, ch, page, front, all);
    } else if (mark_damage(dmg, n, cw, ch)) {   /* whole frame: plain row copies */
        const Uint8 *src = (const Uint8 *)surf->pixels;
        Uint8 *dst = (Uint8 *)fb->mem + (size_t)page * (size_t)ch * (size_t)fb->stride;
        if ((size_t)surf->pitch == (size_t)fb->stride && cw * 4 == fb->stride)
            memcpy(dst, src, (size_t)ch * (size_t)fb->stride);
        else
            for (int y = 0; y < ch; ++y)
                memcpy(dst + (size_t)y * (size_t)fb->stride, src + (size_t)y * (size_t)surf->pitch, (size_t)cw * 4);
        memset(g_pend[page], 0, (size_t)g_tx * (size_t)g_ty);
        if (g_dbl == 1) g_valid[front] = 0;   /* the page going off screen lacks all of it */
        written = g_tx * g_ty;
    } else {
        written = copy_tiles(fb, surf, cw, ch, page, front, all);
    }
    g_valid[page] = 1;
    fbdev_direct_reset();   /* a UI frame is in the framebuffer: the fast path redraws all */
    if (t0) prof_add("blit", prof_us() - t0);
    verify(fb, surf, cw, ch, page, dmg);
    if (g_dbl == 1) fbpan_queue(page, 0, 0, NULL, NULL);   /* lands at the next vblank */
    return written;
}

void fbdev_close(fbdev_t *fb) {
    fbhud_close();
    fbpan_close();
    g_dbl = -1; g_valid[0] = g_valid[1] = 0;
    fbdev_direct_reset();
    if (fb->mem) munmap(fb->mem, fb->len);
    if (fb->fd >= 0) close(fb->fd);
    memset(fb, 0, sizeof(*fb));
    fb->fd = -1;
}
