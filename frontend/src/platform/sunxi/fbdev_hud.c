/* SPDX-License-Identifier: AGPL-3.0-only */
/* The HUD layer over a running game (fbdev_hud.h). The vendor kernel (4.9, "disp2") has four channels;
 * /dev/fb0 is channel 1, z 16. Ours is channel 2 above it. Its pixels are the last rows of the
 * framebuffer's memory, which belong to no page. A setting holds from the next vblank on, and closing
 * /dev/disp undoes nothing: whoever shows a layer has to take it away. */
#define _POSIX_C_SOURCE 200809L
#include "platform/fbdev_hud.h"

#include <stdio.h>
#include <string.h>
#ifdef __linux__
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

enum { SET = 0x47, GET = 0x48, FB_CHANNEL = 1, CHANNEL = 2, Z = 20, BUFS = 3, BUF_ROWS = 192, PAGES_ROWS = 8 * 768 };

/* The kernel's struct disp_layer_config (include/video/sunxi_display2.h). */
typedef struct { long long x, y, w, h; } rect64_t;   /* 32.32 */
typedef struct {
    unsigned long long addr[3];
    struct { unsigned w, h; } size[3];
    unsigned align[3];
    int      format, color_space;   /* 0 = ARGB8888 */
    unsigned right_addr[3];
    _Bool    premultiplied;
    rect64_t crop;
    int      flags, scan;
} layer_fb_t;
typedef struct {
    int           mode;                     /* 0 = a buffer */
    unsigned char z, alpha_mode, alpha;     /* mode 0 = each pixel's own */
    struct { int x, y; unsigned w, h; } win;
    _Bool         b_3d;
    int           mode_3d;
    layer_fb_t    fb;
    unsigned      id;
} layer_info_t;
typedef struct { layer_info_t i; _Bool enable; unsigned channel, layer; } layer_t;
_Static_assert(sizeof(layer_t) == 184, "struct disp_layer_config");

static int g_fd = -1, g_on, g_buf, g_stride, g_row0, g_checked;
static unsigned char *g_mem;
static unsigned long long g_addr;

static int layer_ioctl(int cmd, layer_t *l) {
    unsigned long arg[4] = {0, (unsigned long)l, 1, 0};
    return ioctl(g_fd, (unsigned long)cmd, arg);
}

static int layer_get(unsigned channel, layer_t *l) {
    memset(l, 0, sizeof(*l));
    l->channel = channel;
    return layer_ioctl(GET, l);
}

static int ours(const layer_t *l) { return l->enable && l->i.fb.addr[0] >= g_addr + (unsigned long long)g_row0 * (unsigned)g_stride; }

void fbhud_open(void *mem, int stride, int rows, unsigned long long addr) {
    layer_t fb, l;
    g_mem = mem; g_stride = stride; g_addr = addr; g_row0 = rows - BUFS * BUF_ROWS;
    g_on = g_checked = 0;
    if (g_fd >= 0 || g_row0 < PAGES_ROWS) return;
    g_fd = open("/dev/disp", O_RDWR | O_CLOEXEC);
    if (g_fd < 0) return;
    /* Only on a display that looks as we know it: the framebuffer on its channel (it says nothing while the
     * screen is off), ours free or our own from before a crash. The first use checks again. */
    int good = layer_get(FB_CHANNEL, &fb) == 0 && (!fb.enable || (fb.i.z < Z && fb.i.fb.addr[0] == addr)) && layer_get(CHANNEL, &l) == 0 && (!l.enable || ours(&l));
    if (good && l.enable) { g_on = 1; fbhud_hide(); }
    if (!good) { close(g_fd); g_fd = -1; }
}

int fbhud_can(void) { return g_fd >= 0; }

int fbhud_show(const SDL_Surface *surf, SDL_Rect rc) {
    if (g_fd < 0 || !surf || rc.w <= 0 || rc.h <= 0 || rc.h > BUF_ROWS || rc.w * 4 > g_stride) return 0;
    g_buf = (g_buf + 1) % BUFS;   /* the one on screen is never written */
    size_t at = (size_t)(g_row0 + g_buf * BUF_ROWS) * (size_t)g_stride;
    for (int y = 0; y < rc.h; ++y)
        memcpy(g_mem + at + (size_t)y * (size_t)g_stride, (const Uint8 *)surf->pixels + (size_t)(rc.y + y) * (size_t)surf->pitch + (size_t)rc.x * 4, (size_t)rc.w * 4);
    layer_t l = {.i = {.z = Z, .alpha = 255}, .enable = 1, .channel = CHANNEL};
    l.i.win.x = rc.x; l.i.win.y = rc.y; l.i.win.w = (unsigned)rc.w; l.i.win.h = (unsigned)rc.h;
    l.i.fb.addr[0] = g_addr + at;
    for (int i = 0; i < 3; ++i) { l.i.fb.size[i].w = (unsigned)g_stride / 4; l.i.fb.size[i].h = BUF_ROWS; }
    l.i.fb.color_space = 0x104;     /* as fb0's */
    l.i.fb.premultiplied = 1;
    l.i.fb.crop.w = (long long)rc.w << 32; l.i.fb.crop.h = (long long)rc.h << 32;
    int ok = layer_ioctl(SET, &l) == 0;
    g_on = 1;
    if (ok && !g_checked) {       /* a channel that is not there is no error for the kernel */
        ok = layer_get(CHANNEL, &l) == 0 && ours(&l);
        g_checked = ok;
        fprintf(stderr, "[PocketOS] game hud: %s\n", ok ? "a layer of its own" : "drawn into the pages");
    }
    if (!ok) fbhud_close();
    return ok;
}

void fbhud_hide(void) {
    if (!g_on || g_fd < 0) return;
    layer_t l = {.channel = CHANNEL};
    layer_ioctl(SET, &l);
    g_on = 0;
}

void fbhud_close(void) {
    fbhud_hide();
    if (g_fd >= 0) close(g_fd);
    g_fd = -1;
}
#else
void fbhud_open(void *mem, int stride, int rows, unsigned long long addr) { (void)mem; (void)stride; (void)rows; (void)addr; }
int  fbhud_can(void) { return 0; }
int  fbhud_show(const SDL_Surface *surf, SDL_Rect rc) { (void)surf; (void)rc; return 0; }
void fbhud_hide(void) {}
void fbhud_close(void) {}
#endif
