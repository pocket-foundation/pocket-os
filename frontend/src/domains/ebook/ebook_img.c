/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_img.h"

#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef POCKET_HAVE_LIBJPEG
#include <jpeglib.h>
#endif

#include "stb_image.h"

int ei_info(const unsigned char *data, size_t n, int *w, int *h) {
    int comp = 0;
    if (!data || n == 0 || n > 0x7FFFFFFF) return 0;
    if (!stbi_info_from_memory(data, (int)n, w, h, &comp)) return 0;
    return *w > 0 && *h > 0 && *w <= EI_MAX_DIM && *h <= EI_MAX_DIM;
}

void ei_scale_rgb(const unsigned char *src, int sw, int sh, int cx, int cy, int cw, int ch,
                  unsigned char *dst, int dw, int dh) {
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    int *xs = malloc(sizeof(int) * (size_t)(dw + 1));
    if (!xs) { memset(dst, 0, (size_t)dw * (size_t)dh * 3); return; }
    for (int dx = 0; dx <= dw; ++dx) xs[dx] = cx + (int)((long)dx * cw / dw);
    for (int dy = 0; dy < dh; ++dy) {
        int y0 = cy + (int)((long)dy * ch / dh), y1 = cy + (int)((long)(dy + 1) * ch / dh);
        if (y1 <= y0) y1 = y0 + 1;
        if (y0 >= sh) y0 = sh - 1;
        if (y1 > sh) y1 = sh;
        unsigned char *o = dst + (size_t)dy * (size_t)dw * 3;
        for (int dx = 0; dx < dw; ++dx, o += 3) {
            int x0 = xs[dx], x1 = xs[dx + 1];
            if (x1 <= x0) x1 = x0 + 1;
            if (x0 >= sw) x0 = sw - 1;
            if (x1 > sw) x1 = sw;
            unsigned s0 = 0, s1 = 0, s2 = 0, n = 0;
            for (int y = y0; y < y1; ++y) {
                const unsigned char *p = src + ((size_t)y * (size_t)sw + (size_t)x0) * 3;
                for (int x = x0; x < x1; ++x, p += 3) { s0 += p[0]; s1 += p[1]; s2 += p[2]; ++n; }
            }
            if (!n) n = 1;
            o[0] = (unsigned char)(s0 / n); o[1] = (unsigned char)(s1 / n); o[2] = (unsigned char)(s2 / n);
        }
    }
    free(xs);
}

void ei_cover(const unsigned char *src, int w, int h, unsigned char *dst, int dw, int dh) {
    int cw = w, ch = h, cx = 0, cy = 0;
    if ((long)w * 3 > (long)h * 2) { cw = h * 2 / 3; cx = (w - cw) / 2; }
    else { ch = w * 3 / 2; cy = (h - ch) / 2; }
    ei_scale_rgb(src, w, h, cx, cy, cw, ch, dst, dw, dh);
}

void ei_fit(const unsigned char *src, int w, int h, unsigned char *dst, int bw, int bh, int *dw, int *dh) {
    long a = (long)w * bh, b = (long)h * bw, d = a > b ? a - b : b - a;
    int strip = b > 2 * a;    /* a scroll strip: its top, not a sliver */
    if (strip || d * 100 <= b * 8) {   /* near the box's shape: fill it */
        int cw = w, ch = h;
        if (a > b) cw = (int)((long)h * bw / bh); else ch = (int)((long)w * bh / bw);
        if (cw < 1) cw = 1;
        if (ch < 1) ch = 1;
        *dw = bw; *dh = bh;
        ei_scale_rgb(src, w, h, (w - cw) / 2, strip ? 0 : (h - ch) / 2, cw, ch, dst, bw, bh);
        return;
    }
    if (a > b) { *dw = bw; *dh = (int)((long)h * bw / w); } else { *dh = bh; *dw = (int)((long)w * bh / h); }
    if (*dw < 1) *dw = 1;
    if (*dh < 1) *dh = 1;
    ei_scale_rgb(src, w, h, 0, 0, w, h, dst, *dw, *dh);
}

/* Output size for a w x h source under the caps (never upscaled). */
static void fit_caps(int w, int h, int max_w, int max_h, long max_px, int *dw, int *dh) {
    double s = 1.0;
    if (max_w > 0 && w > max_w) s = (double)max_w / w;
    if (max_h > 0 && h * s > max_h) s = (double)max_h / h;
    if (max_px > 0 && (double)w * h * s * s > (double)max_px) s = sqrt((double)max_px / ((double)w * h));
    *dw = (int)(w * s); *dh = (int)(h * s);
    if (*dw < 1) *dw = 1;
    if (*dh < 1) *dh = 1;
}

/* img (w x h RGB24, malloc'd) -> exactly dw x dh, freeing img when scaled. */
static unsigned char *finish(unsigned char *img, int w, int h, int dw, int dh, int *ow, int *oh) {
    if (dw >= w && dh >= h) { *ow = w; *oh = h; return img; }
    unsigned char *dst = malloc((size_t)dw * (size_t)dh * 3);
    if (dst) ei_scale_rgb(img, w, h, 0, 0, w, h, dst, dw, dh);
    free(img);
    if (!dst) return NULL;
    *ow = dw; *oh = dh;
    return dst;
}

#ifdef POCKET_HAVE_LIBJPEG
/* JPEG via libjpeg-turbo: DCT-domain downscaling (1/2, 1/4, 1/8) decodes a
 * big comic scan straight to near its capped size, scanline by scanline, so
 * neither the full-size image nor stb's component planes are ever in RAM. */
#define EJ_MAX_SRC_PX  (64L * 1024 * 1024)
#define EJ_MAX_PROG_PX (16L * 1024 * 1024)
typedef struct { struct jpeg_error_mgr pub; jmp_buf jb; } ej_err_t;
static void ej_exit(j_common_ptr c) { longjmp(((ej_err_t *)c->err)->jb, 1); }
static void ej_quiet(j_common_ptr c, int lvl) { (void)c; (void)lvl; }

static unsigned char *jpeg_decode(const unsigned char *data, size_t n, int max_w, int max_h, long max_px,
                                  int *ow, int *oh) {
    struct jpeg_decompress_struct cinfo;
    ej_err_t err;
    unsigned char *volatile img = NULL;
    cinfo.err = jpeg_std_error(&err.pub);
    err.pub.error_exit = ej_exit;
    err.pub.emit_message = ej_quiet;
    if (setjmp(err.jb)) { jpeg_destroy_decompress(&cinfo); free(img); return NULL; }
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, data, (unsigned long)n);
    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) longjmp(err.jb, 1);
    int w = (int)cinfo.image_width, h = (int)cinfo.image_height;
    if (w < 1 || h < 1 || w > EI_MAX_DIM || h > EI_MAX_DIM || (long)w * h > EJ_MAX_SRC_PX) longjmp(err.jb, 1);
    /* progressive files keep every DCT coefficient of the full image in RAM */
    if (cinfo.progressive_mode && (long)w * h > EJ_MAX_PROG_PX) longjmp(err.jb, 1);
    int dw, dh;
    fit_caps(w, h, max_w, max_h, max_px, &dw, &dh);
    cinfo.out_color_space = JCS_RGB;
    cinfo.scale_num = 1;
    cinfo.scale_denom = 1;
    for (unsigned d = 8; d >= 2; d /= 2)   /* the smallest DCT scale still >= the target */
        if (w / (int)d >= dw && h / (int)d >= dh) { cinfo.scale_denom = d; break; }
    cinfo.dct_method = JDCT_IFAST;
    jpeg_start_decompress(&cinfo);
    int iw = (int)cinfo.output_width, ih = (int)cinfo.output_height;
    if (cinfo.output_components != 3 || iw < 1 || ih < 1) longjmp(err.jb, 1);
    img = malloc((size_t)iw * (size_t)ih * 3);
    if (!img) longjmp(err.jb, 1);
    while (cinfo.output_scanline < cinfo.output_height) {
        JSAMPROW row = img + (size_t)cinfo.output_scanline * (size_t)iw * 3;
        jpeg_read_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    if (dw > iw) dw = iw;
    if (dh > ih) dh = ih;
    return finish(img, iw, ih, dw, dh, ow, oh);
}
#endif

unsigned char *ei_decode(const unsigned char *data, size_t n, int max_w, int max_h, long max_px,
                         int *out_w, int *out_h) {
    int w = 0, h = 0, comp = 0, dw, dh;
    *out_w = *out_h = 0;
    if (!data || n < 4 || n > 0x7FFFFFFF) return NULL;
#ifdef POCKET_HAVE_LIBJPEG
    if (data[0] == 0xFF && data[1] == 0xD8) {
        unsigned char *j = jpeg_decode(data, n, max_w, max_h, max_px, out_w, out_h);
        if (j) return j;            /* else let stb try (it reports its own errors) */
    }
#endif
    if (!ei_info(data, n, &w, &h) || (long)w * h > EI_MAX_SRC_PX) return NULL;
    unsigned char *img = stbi_load_from_memory(data, (int)n, &w, &h, &comp, 3);
    if (!img) return NULL;
    fit_caps(w, h, max_w, max_h, max_px, &dw, &dh);
    return finish(img, w, h, dw, dh, out_w, out_h);   /* stbi_image_free is plain free() */
}
