/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* /dev/fb0 output for the handheld (no KMS/DRM): mmap + software blit. */
#include <SDL.h>
#include <stddef.h>

typedef struct {
    int   fd;
    void *mem;
    size_t len;
    int   w, h, stride;
} fbdev_t;

int  fbdev_open(fbdev_t *fb);
void fbdev_blit(const fbdev_t *fb, SDL_Surface *surf);
/* Damage blit: writes the n rects the renderer drew this frame (dmg; NULL = the
 * whole frame) plus what the hidden page still lacks from earlier frames, then
 * pans to it at the next vblank. POCKETOS_FB_FULLCHECK=1 compares 64x16 tiles
 * with a shadow copy instead and writes only the changed ones. Returns the
 * number of tiles written. */
int  fbdev_blit_dirty(const fbdev_t *fb, SDL_Surface *surf, const SDL_Rect *dmg, int n);
/* Something else drew to the framebuffer (boot animation hand-over): show
 * page 0; the next blit rewrites everything. */
void fbdev_invalidate(void);
/* Gameplay fast path (frames scaled straight into framebuffer memory):
 * begin waits until the last frame's pan has landed and returns the hidden
 * page (h rows; NULL = unusable); *stale = 1 when that page does not hold a
 * game frame with the current borders (redraw all of it). After writing it,
 * present pans to it at the next vblank (relayout = borders changed: the other
 * page is stale too). Never write the page between present and the next begin.
 * reset: all pages stale (a HUD band or mark went away).
 * ahead = 1: the gpu writes the page. Begin then waits only for the frame before the last one
 * (a third page), so that the gpu can still be busy with the last while the next is made, and
 * present takes something to wait for on the pan thread (ready(arg)) before the page may show.
 * w > 0: the page is only w x h pixels and shown enlarged to the whole panel (fbdev_pan.h). */
void *fbdev_direct_begin(const fbdev_t *fb, int h, int *stale, int ahead);
void  fbdev_direct_present(int relayout, int w, int h, void (*ready)(void *), void *arg);
void  fbdev_direct_reset(void);
/* Block until the last blit's page is on screen (the pan runs on a thread). Call
 * before lighting the backlight, so a wake never shows the previous page. */
void fbdev_flush(void);
/* The page on screen, once it has landed (core/busy.h draws into it while the UI thread is held up). */
void *fbdev_front(const fbdev_t *fb);
void fbdev_close(fbdev_t *fb);
