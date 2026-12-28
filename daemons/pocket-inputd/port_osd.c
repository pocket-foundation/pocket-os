/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd bar over a port (see port_osd.h). Vendor kernel 4.9, "disp2": /dev/fb0 is channel 1, z 16; ours is
 * channel 2, z 20. The pixels are the last rows of the framebuffer's memory, which belong to no page. Closing
 * /dev/disp undoes nothing: the layer stays until somebody takes it away (the UI does so too when it starts). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "port_osd.h"
#include "port_sys.h"

#include <fcntl.h>
#include <linux/fb.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define SHOW_MS 1600
#define NOTE_MS 2600   /* with a line to read */
enum { SET = 0x47, GET = 0x48, FB_CHANNEL = 1, CHANNEL = 2, Z = 20, BUFS = 3, BUF_ROWS = 192, PAGES_ROWS = 8 * 768, MAX = 80 };

/* The kernel's struct disp_layer_config (include/video/sunxi_display2.h), as in fbdev_hud.c. */
typedef struct { long long x, y, w, h; } rect64_t;   /* 32.32 */
typedef struct {
    unsigned long long addr[3];
    struct { unsigned w, h; } size[3];
    unsigned align[3];
    int      format, color_space;
    unsigned right_addr[3];
    _Bool    premultiplied;
    rect64_t crop;
    int      flags, scan;
} layer_fb_t;
typedef struct {
    int           mode;
    unsigned char z, alpha_mode, alpha;
    struct { int x, y; unsigned w, h; } win;
    _Bool         b_3d;
    int           mode_3d;
    layer_fb_t    fb;
    unsigned      id;
} layer_info_t;
typedef struct { layer_info_t i; _Bool enable; unsigned channel, layer; } layer_t;
_Static_assert(sizeof(layer_t) == 184, "struct disp_layer_config");

typedef struct { uint8_t kind, value, pad[2]; uint16_t x, y, w, h; uint32_t at, pairs; } head_t;   /* port_levels.c of the UI */
_Static_assert(sizeof(head_t) == 20, "bars file");

static int g_disp = -1, g_stride, g_row0, g_buf, g_on, g_tried;
static uint8_t *g_mem;
static size_t g_len;
static unsigned long long g_addr;
static uint8_t *g_book;      /* <run>/bars, checked */
static uint32_t g_count, g_words;
static long g_until;

static int layer_ioctl(int cmd, layer_t *l) {
    unsigned long arg[4] = {0, (unsigned long)l, 1, 0};
    return ioctl(g_disp, (unsigned long)cmd, arg);
}

void port_osd_hide(void) {
    if (!g_on || g_disp < 0) return;
    layer_t l = {.channel = CHANNEL};
    layer_ioctl(SET, &l);
    g_on = 0;
}

static int read_book(void) {
    char p[256];
    struct stat st;
    int fd = open(ps_run("bars", p, sizeof(p)), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    if (fstat(fd, &st) == 0 && st.st_size > 8 && st.st_size < (8 << 20) && (g_book = malloc((size_t)st.st_size)) != NULL) {
        size_t n = 0;
        ssize_t k;
        while (n < (size_t)st.st_size && (k = read(fd, g_book + n, (size_t)st.st_size - n)) > 0) n += (size_t)k;
        uint32_t c;
        memcpy(&c, g_book + 4, 4);
        size_t head = 8 + (size_t)c * sizeof(head_t);
        if (n == (size_t)st.st_size && !memcmp(g_book, "PKB1", 4) && c > 0 && c <= MAX && head < n) { g_count = c; g_words = (uint32_t)((n - head) / 4); }
        else { free(g_book); g_book = NULL; }
    }
    close(fd);
    return g_book != NULL;
}

static int open_layer(void) {
    struct fb_fix_screeninfo fi;
    int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fd < 0) return 0;
    if (ioctl(fd, FBIOGET_FSCREENINFO, &fi) == 0 && fi.line_length > 0) {
        void *m = mmap(NULL, fi.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (m != MAP_FAILED) g_mem = m;
    }
    close(fd);
    if (!g_mem) return 0;
    g_len = fi.smem_len; g_stride = (int)fi.line_length; g_addr = fi.smem_start;
    g_row0 = (int)(g_len / (size_t)g_stride) - BUFS * BUF_ROWS;
    if (g_row0 < PAGES_ROWS) return 0;
    g_disp = open("/dev/disp", O_RDWR | O_CLOEXEC);
    if (g_disp < 0) return 0;
    /* Only where our channel is free or still ours: a port may drive the display in its own way. */
    layer_t l = {.channel = CHANNEL};
    return layer_ioctl(GET, &l) == 0 && (!l.enable || l.i.fb.addr[0] >= g_addr + (unsigned long long)g_row0 * (unsigned)g_stride);
}

static void close_layer(void) {
    if (g_mem) munmap(g_mem, g_len);
    if (g_disp >= 0) close(g_disp);
    g_mem = NULL; g_disp = -1;
}

/* Bounds are checked here: the file is only as good as whoever wrote it. */
static int draw(const head_t *h, uint8_t *to) {
    const uint8_t *px = g_book + 8 + g_count * sizeof(head_t);
    if (!h->w || !h->h || h->w * 4 > g_stride || h->h > BUF_ROWS || h->at > g_words || h->pairs > (g_words - h->at) / 2) return 0;
    uint32_t i = 0, left = 0, c = 0, pair[2];
    for (int y = 0; y < h->h; ++y) {
        uint32_t *row = (uint32_t *)(void *)(to + (size_t)y * (size_t)g_stride);
        for (int x = 0; x < h->w; ++x) {
            while (!left) {
                if (i >= h->pairs) return 0;
                memcpy(pair, px + (h->at + (size_t)i++ * 2) * 4, 8);
                left = pair[0]; c = pair[1];
            }
            row[x] = c; --left;
        }
    }
    return 1;
}

void port_osd_show(int kind, int value, long now) {
    if (!g_tried) {
        g_tried = 1;
        if (!read_book() || !open_layer()) { close_layer(); fprintf(stderr, "pocket-inputd: no bar over this port\n"); }
    }
    if (g_disp < 0 || !g_book) return;
    head_t h;
    uint32_t i = 0;
    for (; i < g_count; ++i) {
        memcpy(&h, g_book + 8 + i * sizeof(h), sizeof(h));
        if (h.kind == kind && h.value == value) break;
    }
    if (i == g_count) return;
    g_buf = (g_buf + 1) % BUFS;   /* the one on screen is never written */
    size_t at = (size_t)(g_row0 + g_buf * BUF_ROWS) * (size_t)g_stride;
    if (!draw(&h, g_mem + at)) return;
    layer_t l = {.i = {.z = Z, .alpha = 255}, .enable = 1, .channel = CHANNEL};
    l.i.win.x = h.x; l.i.win.y = h.y; l.i.win.w = h.w; l.i.win.h = h.h;
    l.i.fb.addr[0] = g_addr + at;
    for (int k = 0; k < 3; ++k) { l.i.fb.size[k].w = (unsigned)g_stride / 4; l.i.fb.size[k].h = BUF_ROWS; }
    l.i.fb.color_space = 0x104;     /* as fb0's */
    l.i.fb.premultiplied = 1;
    l.i.fb.crop.w = (long long)h.w << 32; l.i.fb.crop.h = (long long)h.h << 32;
    if (layer_ioctl(SET, &l) != 0) return;
    g_on = 1;
    g_until = now + (kind == OSD_VOL || kind == OSD_LIGHT ? SHOW_MS : NOTE_MS);
}

long port_osd_tick(long now) {
    if (!g_on) return -1;
    if (now >= g_until) { port_osd_hide(); return -1; }
    return g_until - now;
}

void port_osd_end(void) {
    port_osd_hide();
    close_layer();
    free(g_book);
    g_book = NULL;
    g_tried = 0;
}
