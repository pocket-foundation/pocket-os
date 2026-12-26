/* SPDX-License-Identifier: AGPL-3.0-only */
#include "device.h"
#include "scene.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCR_W DEV_SCREEN_W
#define SCR_H DEV_SCREEN_H

/* Plate crop: the union of every region (x 320..704, y 262..604). */
#define PX0 320
#define PY0 262
#define PW  384
#define PH  342

/* Geometry printed by scripts/make-bootlogo.py (mark and lettering placement). */
typedef struct { int x, y, w, h; } rect_t;
enum { R_SUB, R_OS, R_WM, R_MARK, R_STEPS, R_COUNT };
static const rect_t REG[R_COUNT] = {
    {430, 572, 164, 28}, {583, 489, 105, 62}, {336, 489, 352, 62},
    {424, 262, 176, 172}, {463, 576, 98, 20},
};
#define OS_X 583   /* the coral "OS" starts here inside the wordmark rect */

static uint32_t *g_plate;          /* PW x PH, 0xRRGGBB */
static uint8_t  *g_mask;           /* PW x PH text coverage 0..255 */
static uint32_t  g_scratch[176 * 172];   /* the largest region (mark) */
static uint32_t  g_sig[R_COUNT][12], g_rest[R_COUNT][12];
static int       g_have_prev;

static inline int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

static inline uint32_t lerp_rgb(uint32_t a, uint32_t b, int t /* 0..256 */) {
    uint32_t rb = (((a & 0xFF00FFu) * (uint32_t)(256 - t) + (b & 0xFF00FFu) * (uint32_t)t) >> 8) & 0xFF00FFu;
    uint32_t g  = (((a & 0x00FF00u) * (uint32_t)(256 - t) + (b & 0x00FF00u) * (uint32_t)t) >> 8) & 0x00FF00u;
    return rb | g;
}

static inline uint32_t pack(const canvas_t *c, uint32_t rgb) {
    uint32_t p = (((rgb >> 16) & 0xFF) << c->ro) | (((rgb >> 8) & 0xFF) << c->go) | ((rgb & 0xFF) << c->bo);
    if (c->to >= 0) p |= 0xFFu << c->to;
    return p;
}
static inline uint32_t unpack(const canvas_t *c, uint32_t p) {
    return (((p >> c->ro) & 0xFF) << 16) | (((p >> c->go) & 0xFF) << 8) | ((p >> c->bo) & 0xFF);
}

/* ---- BMP (24/32-bit BI_RGB, bottom-up or top-down) ---- */
static uint32_t *load_bmp(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    uint8_t h[54];
    uint32_t *img = NULL;
    if (fread(h, 1, 54, fp) != 54 || h[0] != 'B' || h[1] != 'M') goto out;
    uint32_t off = h[10] | h[11] << 8 | h[12] << 16 | (uint32_t)h[13] << 24;
    int32_t w = (int32_t)(h[18] | h[19] << 8 | h[20] << 16 | (uint32_t)h[21] << 24);
    int32_t ht = (int32_t)(h[22] | h[23] << 8 | h[24] << 16 | (uint32_t)h[25] << 24);
    int bpp = h[28] | h[29] << 8;
    int top_down = ht < 0;
    if (top_down) ht = -ht;
    if (w != SCR_W || ht != SCR_H || (bpp != 24 && bpp != 32)) goto out;
    size_t row = ((size_t)w * (size_t)(bpp / 8) + 3) & ~(size_t)3;
    uint8_t *buf = malloc(row);
    img = malloc((size_t)SCR_W * SCR_H * 4);
    if (!buf || !img || fseek(fp, (long)off, SEEK_SET) != 0) { free(buf); free(img); img = NULL; goto out; }
    for (int y = 0; y < SCR_H; ++y) {
        if (fread(buf, 1, row, fp) != row) { free(img); img = NULL; break; }
        uint32_t *dst = img + (size_t)(top_down ? y : SCR_H - 1 - y) * SCR_W;
        for (int x = 0; x < SCR_W; ++x) {
            const uint8_t *p = buf + (size_t)x * (size_t)(bpp / 8);
            dst[x] = (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0];
        }
    }
    free(buf);
out:
    fclose(fp);
    return img;
}

static int in_rect(int x, int y, rect_t r) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

/* Coverage of a text pixel: (px - bg) / (ink - bg) on the channel with the most contrast. */
static uint8_t coverage(uint32_t px, uint32_t ink) {
    int best = 0, sh = 0;
    for (int s = 0; s <= 16; s += 8) {
        int d = (int)((ink >> s) & 0xFF) - (int)((C_BG >> s) & 0xFF);
        if (abs(d) > abs(best)) { best = d; sh = s; }
    }
    int v = (int)((px >> sh) & 0xFF) - (int)((C_BG >> sh) & 0xFF);
    return (uint8_t)clampi(v * 255 / best, 0, 255);
}

static void rest_sigs(void);

int scene_init(const char *bmp_path, canvas_t *c) {
    uint32_t *img = load_bmp(bmp_path);
    if (!img) { fprintf(stderr, "pocket-boot: cannot load plate %s\n", bmp_path); return -1; }
    if (c) {   /* Is the U-Boot splash still on screen? Sample a grid. */
        int bad = 0, n = 0;
        for (int y = 4; y < SCR_H && y < c->h; y += 16)
            for (int x = 4; x < SCR_W && x < c->w; x += 16, ++n) {
                uint32_t a = img[(size_t)y * SCR_W + x];
                uint32_t b = unpack(c, *(uint32_t *)(c->mem + (size_t)y * c->stride + (size_t)x * 4));
                for (int s = 0; s <= 16; s += 8)
                    if (abs((int)((a >> s) & 0xFF) - (int)((b >> s) & 0xFF)) > 12) { ++bad; break; }
            }
        if (bad * 20 > n) {   /* > 5 % differ: draw the plate once (never a clear) */
            for (int y = 0; y < SCR_H && y < c->h; ++y) {
                uint32_t *d = (uint32_t *)(c->mem + (size_t)y * c->stride);
                for (int x = 0; x < SCR_W && x < c->w; ++x) d[x] = pack(c, img[(size_t)y * SCR_W + x]);
            }
            fprintf(stderr, "pocket-boot: screen did not show the splash (%d/%d), drew the plate\n", bad, n);
        }
    }
    g_plate = malloc((size_t)PW * PH * 4);
    g_mask = calloc((size_t)PW * PH, 1);
    if (!g_plate || !g_mask) { free(img); return -1; }
    for (int y = 0; y < PH; ++y)
        for (int x = 0; x < PW; ++x) {
            int sx = PX0 + x, sy = PY0 + y;
            uint32_t p = img[(size_t)sy * SCR_W + sx];
            g_plate[y * PW + x] = p;
            if (in_rect(sx, sy, REG[R_WM])) g_mask[y * PW + x] = coverage(p, sx >= OS_X ? C_BRAND_OS : C_TEXT);
            else if (in_rect(sx, sy, REG[R_SUB])) g_mask[y * PW + x] = coverage(p, C_MUTED);
        }
    free(img);
    rest_sigs();
    return 0;
}

void scene_free(void) { free(g_plate); free(g_mask); g_plate = NULL; g_mask = NULL; }

/* ---- drawing into the scratch buffer (region-local) ---- */
typedef struct { rect_t r; uint32_t *px; } tgt_t;

static void fill(tgt_t *t, uint32_t c) { for (int i = 0; i < t->r.w * t->r.h; ++i) t->px[i] = c; }

/* Anti-aliased rounded box (signed distance, 1 px ramp), clipped to the target. */
static void rbox(tgt_t *t, double x0, double y0, double x1, double y1, double rad, uint32_t col) {
    if (x1 - x0 <= 0 || y1 - y0 <= 0) return;
    double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2, hy = (y1 - y0) / 2;
    if (rad > hx) rad = hx;
    if (rad > hy) rad = hy;
    int ix0 = clampi((int)floor(x0), t->r.x, t->r.x + t->r.w), ix1 = clampi((int)ceil(x1), t->r.x, t->r.x + t->r.w);
    int iy0 = clampi((int)floor(y0), t->r.y, t->r.y + t->r.h), iy1 = clampi((int)ceil(y1), t->r.y, t->r.y + t->r.h);
    for (int y = iy0; y < iy1; ++y) {
        double qy = fabs(y + 0.5 - cy) - (hy - rad);
        uint32_t *row = t->px + (y - t->r.y) * t->r.w - t->r.x;
        for (int x = ix0; x < ix1; ++x) {
            double qx = fabs(x + 0.5 - cx) - (hx - rad);
            double d;
            if (qx <= 0 || qy <= 0) d = (qx > qy ? qx : qy) - rad;
            else d = sqrt(qx * qx + qy * qy) - rad;
            double cov = 0.5 - d;
            if (cov <= 0) continue;
            row[x] = cov >= 1 ? col : lerp_rgb(row[x], col, (int)(cov * 256 + 0.5));
        }
    }
}

/* The mark from the plate, its lamp dimmed towards bg (1 = the plate itself). */
static void draw_mark(tgt_t *t, float lit) {
    rect_t m = REG[R_MARK];
    int a = (int)(lit * 256 + 0.5f);
    int x0 = m.x > t->r.x ? m.x : t->r.x, x1 = m.x + m.w < t->r.x + t->r.w ? m.x + m.w : t->r.x + t->r.w;
    int y0 = m.y > t->r.y ? m.y : t->r.y, y1 = m.y + m.h < t->r.y + t->r.h ? m.y + m.h : t->r.y + t->r.h;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            t->px[(y - t->r.y) * t->r.w + (x - t->r.x)] = lerp_rgb(C_BG, g_plate[(y - PY0) * PW + (x - PX0)], a);
}

static void draw_text(tgt_t *t, rect_t tr, uint32_t col, uint32_t col_os, float op) {
    int a = (int)(op * 256 + 0.5f);
    if (a <= 0) return;
    int x0 = tr.x > t->r.x ? tr.x : t->r.x, x1 = tr.x + tr.w < t->r.x + t->r.w ? tr.x + tr.w : t->r.x + t->r.w;
    int y0 = tr.y > t->r.y ? tr.y : t->r.y, y1 = tr.y + tr.h < t->r.y + t->r.h ? tr.y + tr.h : t->r.y + t->r.h;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            int m = g_mask[(y - PY0) * PW + (x - PX0)];
            if (!m) continue;
            uint32_t *p = &t->px[(y - t->r.y) * t->r.w + (x - t->r.x)];
            *p = lerp_rgb(*p, x >= OS_X ? col_os : col, (m * a + 128) >> 8);
        }
}

/* Whole scene clipped to one region, back to front. */
static void compose(tgt_t *t, const boot_state_t *s) {
    fill(t, C_BG);
    draw_mark(t, s->mark);
    draw_text(t, REG[R_WM], C_TEXT, s->os, s->wm);
    draw_text(t, REG[R_SUB], C_MUTED, C_MUTED, s->sub);
    for (int i = 0; i < 4; ++i) {
        double w = 16.0 * s->step_s[i];
        if (w <= 0.01) continue;
        double x = 465 + i * 26 + (16 - w) / 2, y = 578 + (16 - w) / 2;
        rbox(t, x, y, x + w, y + w, 5.0 * s->step_s[i], s->step_c[i]);
    }
}

/* ---- dirty tracking ---- */
static uint32_t qf(float v, float k) { return (uint32_t)lrintf(v * k); }

static void sigs(const boot_state_t *s, uint32_t out[R_COUNT][12]) {
    memset(out, 0, sizeof(uint32_t) * R_COUNT * 12);
    out[R_MARK][0] = qf(s->mark, 1024);
    out[R_WM][0] = out[R_OS][0] = qf(s->wm, 1024);
    out[R_WM][1] = out[R_OS][1] = s->os;
    for (int k = R_SUB; k <= R_STEPS; k += R_STEPS - R_SUB) {
        out[k][0] = qf(s->sub, 1024);
        for (int i = 0; i < 4; ++i) { out[k][1 + 2 * i] = s->step_c[i]; out[k][2 + 2 * i] = qf(s->step_s[i], 1024); }
    }
}

static void rest_sigs(void) {
    boot_state_t r;
    boot_state(0, -1, &r);
    sigs(&r, g_rest);
    memcpy(g_sig, g_rest, sizeof(g_sig));   /* frame 0 is the plate */
    g_have_prev = 1;
}

static void put_plate(canvas_t *c, rect_t r) {
    for (int y = r.y; y < r.y + r.h && y < c->h; ++y) {
        uint32_t *d = (uint32_t *)(c->mem + (size_t)y * c->stride);
        const uint32_t *s = g_plate + (y - PY0) * PW - PX0;
        for (int x = r.x; x < r.x + r.w && x < c->w; ++x) d[x] = pack(c, s[x]);
    }
}

static void put_scratch(canvas_t *c, rect_t r) {
    for (int y = r.y; y < r.y + r.h && y < c->h; ++y) {
        uint32_t *d = (uint32_t *)(c->mem + (size_t)y * c->stride);
        const uint32_t *s = g_scratch + (y - r.y) * r.w - r.x;
        for (int x = r.x; x < r.x + r.w && x < c->w; ++x) d[x] = pack(c, s[x]);
    }
}

int scene_update(canvas_t *c, const boot_state_t *s) {
    uint32_t now[R_COUNT][12];
    sigs(s, now);
    int dirty[R_COUNT], px = 0;
    for (int k = 0; k < R_COUNT; ++k) dirty[k] = memcmp(now[k], g_sig[k], sizeof(now[k])) != 0;
    if (dirty[R_WM]) dirty[R_OS] = 0;      /* WM contains OS */
    if (dirty[R_SUB]) dirty[R_STEPS] = 0;  /* SUB contains STEPS */
    for (int k = 0; k < R_COUNT; ++k) {
        if (!dirty[k]) continue;
        rect_t r = REG[k];
        if (memcmp(now[k], g_rest[k], sizeof(now[k])) == 0) {
            put_plate(c, r);
        } else {
            tgt_t t = {r, g_scratch};
            compose(&t, s);
            put_scratch(c, r);
        }
        px += r.w * r.h;
    }
    memcpy(g_sig, now, sizeof(now));
    return px;
}

int scene_finish(canvas_t *c) {
    boot_state_t e;
    boot_state(0, -1, &e);   /* the mark at rest ... */
    e.wm = 0; e.sub = 0;     /* ... on a bare canvas */
    for (int i = 0; i < 4; ++i) { e.step_c[i] = C_BG; e.step_s[i] = 0; }
    return scene_update(c, &e);
}
