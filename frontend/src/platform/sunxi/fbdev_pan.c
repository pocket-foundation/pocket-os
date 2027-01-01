/* SPDX-License-Identifier: AGPL-3.0-only */
/* The queue of framebuffer pages and the thread that pans to them (fbdev_pan.h). */
#define _POSIX_C_SOURCE 200809L
#include "platform/sunxi/fbdev_pan.h"
#include "core/sys_hw.h"
#include "core/vblank.h"

#include <SDL.h>
#ifdef __linux__
#include <linux/fb.h>
#include <sys/ioctl.h>
#endif

static int g_fd = -1, g_rows, g_front, g_small;   /* small: the front page is shown enlarged */
#ifdef __linux__
static struct fb_var_screeninfo g_vi;
#endif
static SDL_Thread *g_thr;
static SDL_mutex  *g_mx;
static SDL_cond   *g_cv;
static struct { int page, w, h; Uint64 asked; void (*ready)(void *); void *arg; } g_req[FBPAN_QUEUE];   /* the next one first */
static int         g_reqs;   /* how many; the first stays here until it is on screen */
static int         g_quit;

static void pan_to(int page, int w, int h) {
#ifdef __linux__
    if (g_fd < 0) return;
    struct fb_var_screeninfo vi = g_vi;
    vi.xoffset = 0;
    vi.yoffset = (unsigned)(page * g_rows);
    if (w > 0) { vi.xres = (unsigned)w; vi.yres = (unsigned)h; }
    if (ioctl(g_fd, FBIOPAN_DISPLAY, &vi) == 0) { g_front = page; g_small = w > 0; vblank_note(); }   /* returned at the vblank */
#else
    (void)page; (void)w; (void)h;
#endif
}

/* The gpu was not done at the vblank a page was meant for, though the page was handed over in good time. Not in
 * a game that shows a picture every second or third vblank: its pages wait on purpose (vblank_beat()). */
#define VB_US 16667u
static SDL_atomic_t g_gpu_late;
static void gpu_done(Uint64 asked, Uint64 landed) {
    Uint64 now = vblank_now_us();
    if (landed && !vblank_beaten() && asked < landed + VB_US * 4 / 5 && now > landed + VB_US && now < landed + 4 * VB_US)
        SDL_AtomicSet(&g_gpu_late, 1);
}
int fbpan_gpu_late(void) { return SDL_AtomicSet(&g_gpu_late, 0); }

static int pan_thread(void *arg) {
    (void)arg;
    Uint64 landed = 0;
    sys_hw_nice(-15);   /* a moment's work, but a missed vblank when it comes late */
    SDL_LockMutex(g_mx);
    for (;;) {
        while (!g_reqs && !g_quit) SDL_CondWait(g_cv, g_mx);
        if (g_quit) break;
        int page = g_req[0].page, w = g_req[0].w, h = g_req[0].h;
        void (*ready)(void *) = g_req[0].ready, *ready_arg = g_req[0].arg;
        Uint64 asked = g_req[0].asked;
        SDL_UnlockMutex(g_mx);
        if (ready) { ready(ready_arg); gpu_done(asked, landed); }
        vblank_hold();
        pan_to(page, w, h);        /* blocks until the vblank that shows it */
        landed = vblank_now_us();
        SDL_LockMutex(g_mx);
        for (int i = 1; i < g_reqs; ++i) g_req[i - 1] = g_req[i];
        --g_reqs;
        SDL_CondBroadcast(g_cv);
    }
    SDL_UnlockMutex(g_mx);
    return 0;
}

unsigned fbpan_open(int fd, int rows) {
    g_fd = fd;
    g_rows = rows;
#ifdef __linux__
    if (ioctl(g_fd, FBIOGET_VSCREENINFO, &g_vi) == 0) return g_vi.yres_virtual;
#endif
    return 0;
}

void fbpan_thread(void) {
    g_mx = SDL_CreateMutex();
    g_cv = SDL_CreateCond();
    g_quit = g_reqs = 0;
    if (g_mx && g_cv) g_thr = SDL_CreateThread(pan_thread, "fbpan", NULL);
}

int fbpan_threaded(void) { return g_thr != NULL; }
int fbpan_front(void) { return g_front; }

int fbpan_wait(int left) {
    if (!g_thr) return g_front == 0;
    SDL_LockMutex(g_mx);
    while (g_reqs > left) SDL_CondWait(g_cv, g_mx);
    int page = -1;
    for (int used = 1; used;) {
        used = ++page == g_front;
        for (int i = 0; i < g_reqs; ++i) used |= page == g_req[i].page;
    }
    SDL_UnlockMutex(g_mx);
    return page;
}

void fbpan_queue(int page, int w, int h, void (*ready)(void *), void *arg) {
    if (!g_thr) { if (ready) ready(arg); pan_to(page, w, h); return; }
    SDL_LockMutex(g_mx);
    g_req[g_reqs].page = page; g_req[g_reqs].w = w; g_req[g_reqs].h = h;
    g_req[g_reqs].ready = ready; g_req[g_reqs].arg = arg; g_req[g_reqs].asked = vblank_now_us();
    ++g_reqs;
    SDL_CondSignal(g_cv);
    SDL_UnlockMutex(g_mx);
}

void fbpan_close(void) {
    fbpan_wait(0);
    if (g_thr) {
        SDL_LockMutex(g_mx);
        g_quit = 1;
        SDL_CondBroadcast(g_cv);
        SDL_UnlockMutex(g_mx);
        SDL_WaitThread(g_thr, NULL);
        g_thr = NULL;
        SDL_DestroyCond(g_cv); g_cv = NULL;
        SDL_DestroyMutex(g_mx); g_mx = NULL;
    }
    if (g_front != 0 || g_small) pan_to(0, 0, 0);   /* the next one to use the framebuffer expects page 0 */
    g_fd = -1;
}
