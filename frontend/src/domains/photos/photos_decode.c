/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/photos/photos_decode.h"
#include "domains/photos/photos_priv.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef POCKET_HAVE_LIBJPEG
#include <jpeglib.h>
#include <setjmp.h>
#endif

#include "stb_image.h"

/* ---- EXIF (JPEG APP1): orientation + DateTimeOriginal ---- */
static unsigned rd16(const unsigned char *p, int le) { return le ? (unsigned)(p[0] | p[1] << 8) : (unsigned)(p[0] << 8 | p[1]); }
static unsigned long rd32(const unsigned char *p, int le) {
    return le ? ((unsigned long)p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24)
              : ((unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 | (unsigned long)p[2] << 8 | (unsigned long)p[3]);
}

/* Walks one IFD of the TIFF block t[0..n). Returns the Exif sub-IFD offset (0 none). */
static unsigned long exif_ifd(const unsigned char *t, size_t n, unsigned long off, int le, int *orient, char *taken) {
    if (off + 2 > n) return 0;
    unsigned cnt = rd16(t + off, le);
    unsigned long sub = 0;
    for (unsigned i = 0; i < cnt; ++i) {
        unsigned long e = off + 2 + 12ul * i;
        if (e + 12 > n) break;
        unsigned tag = rd16(t + e, le), type = rd16(t + e + 2, le);
        unsigned long count = rd32(t + e + 4, le);
        if (tag == 0x0112 && type == 3) *orient = (int)rd16(t + e + 8, le);
        else if (tag == 0x8769) sub = rd32(t + e + 8, le);
        else if (tag == 0x9003 && type == 2 && count >= 19) {
            unsigned long vo = rd32(t + e + 8, le);
            if (vo + 19 <= n) { memcpy(taken, t + vo, 19); taken[19] = '\0'; }
        }
    }
    return sub;
}

/* Quarter turns (clockwise) that make the picture upright; fills taken. */
static int exif_scan(const unsigned char *buf, size_t n, char *taken) {
    if (n < 4 || buf[0] != 0xFF || buf[1] != 0xD8) return 0;
    size_t p = 2;
    while (p + 4 <= n && buf[p] == 0xFF) {
        unsigned mk = buf[p + 1], len = (unsigned)(buf[p + 2] << 8 | buf[p + 3]);
        if (mk == 0xDA || mk == 0xD9 || len < 2) break;
        if (mk == 0xE1 && len >= 16 && p + 2 + len <= n && !memcmp(buf + p + 4, "Exif\0\0", 6)) {
            const unsigned char *t = buf + p + 10;
            size_t tn = len - 8;
            int le = (t[0] == 'I' && t[1] == 'I');
            if (!le && !(t[0] == 'M' && t[1] == 'M')) return 0;
            int orient = 1;
            unsigned long sub = exif_ifd(t, tn, rd32(t + 4, le), le, &orient, taken);
            if (sub) exif_ifd(t, tn, sub, le, &orient, taken);
            switch (orient) {   /* mirrored variants: nearest plain turn */
            case 3: case 4: return 2;
            case 5: case 6: return 1;
            case 7: case 8: return 3;
            default: return 0;
            }
        }
        p += 2 + len;
    }
    return 0;
}

static int exif_read(FILE *f, char *taken) {
    taken[0] = '\0';
    unsigned char *buf = malloc(65536);   /* heap: the worker's stack is small */
    if (!buf) return 0;
    size_t n = fread(buf, 1, 65536, f);
    rewind(f);
    int q = exif_scan(buf, n, taken);
    free(buf);
    return q;
}

/* ---- pixels ---- */
static uint32_t flat(unsigned r, unsigned g, unsigned b, unsigned a, uint32_t matte, int keep_alpha) {
    if (keep_alpha) return a << 24 | r << 16 | g << 8 | b;
    unsigned mr = (matte >> 16) & 255, mg = (matte >> 8) & 255, mb = matte & 255;
    r = (r * a + mr * (255 - a)) / 255; g = (g * a + mg * (255 - a)) / 255; b = (b * a + mb * (255 - a)) / 255;
    return 0xFF000000u | r << 16 | g << 8 | b;
}

/* Box-averages the (cx, cy, cw, ch) region of src (sw wide, comp 3 or 4) into dw x dh. */
static void box_scale(const unsigned char *src, int sw, int comp, int cx, int cy, int cw, int ch,
                      uint32_t *dst, int dw, int dh, uint32_t matte, int keep_alpha) {
    for (int dy = 0; dy < dh; ++dy) {
        int y0 = cy + (int)((long)dy * ch / dh), y1 = cy + (int)((long)(dy + 1) * ch / dh);
        if (y1 <= y0) y1 = y0 + 1;
        for (int dx = 0; dx < dw; ++dx) {
            int x0 = cx + (int)((long)dx * cw / dw), x1 = cx + (int)((long)(dx + 1) * cw / dw);
            if (x1 <= x0) x1 = x0 + 1;
            unsigned long s[4] = {0, 0, 0, 0}, cnt = 0;
            for (int y = y0; y < y1; ++y) {
                const unsigned char *q = src + ((size_t)y * (size_t)sw + (size_t)x0) * (size_t)comp;
                for (int x = x0; x < x1; ++x, q += comp) {
                    s[0] += q[0]; s[1] += q[1]; s[2] += q[2]; s[3] += comp == 4 ? q[3] : 255; ++cnt;
                }
            }
            dst[(size_t)dy * (size_t)dw + (size_t)dx] =
                flat((unsigned)(s[0] / cnt), (unsigned)(s[1] / cnt), (unsigned)(s[2] / cnt), (unsigned)(s[3] / cnt),
                     matte, keep_alpha);
        }
    }
}

/* Rotates w x h by q clockwise quarter turns into a new buffer (frees src). */
static uint32_t *rotate(uint32_t *src, int *w, int *h, int q) {
    if (q == 0) return src;
    int sw = *w, sh = *h, nw = (q & 1) ? sh : sw, nh = (q & 1) ? sw : sh;
    uint32_t *d = malloc((size_t)nw * (size_t)nh * 4);
    if (!d) { free(src); return NULL; }
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            int nx, ny;
            if (q == 1) { nx = sh - 1 - y; ny = x; }
            else if (q == 2) { nx = sw - 1 - x; ny = sh - 1 - y; }
            else { nx = y; ny = sw - 1 - x; }
            d[(size_t)ny * (size_t)nw + (size_t)nx] = src[(size_t)y * (size_t)sw + (size_t)x];
        }
    free(src);
    *w = nw; *h = nh;
    return d;
}

#ifdef POCKET_HAVE_LIBJPEG
/* JPEG via libjpeg-turbo, DCT-scaled by 1/denom (1, 2, 4, 8): a 24 MP photo
 * shown at <= 2048 px never exists at full size in RAM. RGB, *iw x *ih. */
typedef struct { struct jpeg_error_mgr pub; jmp_buf jb; } pj_err_t;
static void pj_exit(j_common_ptr c) { longjmp(((pj_err_t *)c->err)->jb, 1); }
static void pj_quiet(j_common_ptr c, int lvl) { (void)c; (void)lvl; }

static unsigned char *jpeg_scaled(FILE *f, unsigned denom, int *iw, int *ih) {
    struct jpeg_decompress_struct ci;
    pj_err_t err;
    unsigned char *volatile img = NULL;
    ci.err = jpeg_std_error(&err.pub);
    err.pub.error_exit = pj_exit;
    err.pub.emit_message = pj_quiet;
    if (setjmp(err.jb)) { jpeg_destroy_decompress(&ci); free(img); return NULL; }
    jpeg_create_decompress(&ci);
    jpeg_stdio_src(&ci, f);
    if (jpeg_read_header(&ci, TRUE) != JPEG_HEADER_OK) longjmp(err.jb, 1);
    ci.out_color_space = JCS_RGB;
    ci.scale_num = 1;
    ci.scale_denom = denom;
    jpeg_start_decompress(&ci);
    int w = (int)ci.output_width, h = (int)ci.output_height;
    if (ci.output_components != 3 || w < 1 || h < 1) longjmp(err.jb, 1);
    img = malloc((size_t)w * (size_t)h * 3);
    if (!img) longjmp(err.jb, 1);
    while (ci.output_scanline < ci.output_height) {
        JSAMPROW row = img + (size_t)ci.output_scanline * (size_t)w * 3;
        jpeg_read_scanlines(&ci, &row, 1);
    }
    jpeg_finish_decompress(&ci);
    jpeg_destroy_decompress(&ci);
    *iw = w; *ih = h;
    return img;
}
#endif

int phd_load(const char *path, int thumb, int tw, int th, int max_w, int max_h, long max_px,
             uint32_t matte, phd_result_t *out) {
    memset(out, 0, sizeof(*out));
    out->err = PHD_BAD;
    FILE *f = fopen(path, "rb");
    if (!f) return out->err;
    unsigned char magic[2] = {0, 0};
    int is_jpeg = fread(magic, 1, 2, f) == 2 && magic[0] == 0xFF && magic[1] == 0xD8;
    rewind(f);
    int q = is_jpeg ? exif_read(f, out->taken) : 0;
    int w = 0, h = 0, comp = 0;
    if (!stbi_info_from_file(f, &w, &h, &comp) || w < 1 || h < 1 || w > 16384 || h > 16384) { fclose(f); return out->err; }
    out->ow = (q & 1) ? h : w;
    out->oh = (q & 1) ? w : h;
    if ((long)w * h > (is_jpeg ? PH_JPEG_MAX_PX : PH_OTHER_MAX_PX)) { fclose(f); return out->err = PHD_TOO_BIG; }
    int req = (comp == 2 || comp == 4) ? 4 : 3;
    int uw = out->ow, uh = out->oh, dw, dh, cx = 0, cy = 0, cw = w, ch = h;
    if (thumb) {
        dw = tw; dh = th;
        if ((long)uw * th > (long)uh * tw) { int c = (int)((long)uh * tw / th); if (c < 1) c = 1;
            if (q & 1) { ch = c; cy = (h - c) / 2; } else { cw = c; cx = (w - c) / 2; } }
        else { int c = (int)((long)uw * th / tw); if (c < 1) c = 1;
            if (q & 1) { cw = c; cx = (w - c) / 2; } else { ch = c; cy = (h - c) / 2; } }
    } else {
        double s = 1.0;
        if (uw > max_w) s = (double)max_w / uw;
        if (uh * s > max_h) s = (double)max_h / uh;
        if ((double)uw * s * uh * s > (double)max_px) s = sqrt((double)max_px / ((double)uw * uh));
        dw = (int)(uw * s + 0.5); dh = (int)(uh * s + 0.5);
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
    }
    int sw = (q & 1) ? dh : dw, sh = (q & 1) ? dw : dh;   /* scaled size before the turn */
    unsigned char *img = NULL;
#ifdef POCKET_HAVE_LIBJPEG
    if (is_jpeg && req == 3) {
        unsigned d = 8;   /* the smallest DCT scale whose crop still covers the target */
        while (d > 1 && (cw / (int)d < sw || ch / (int)d < sh)) d /= 2;
        int iw = 0, ih = 0;
        rewind(f);
        img = jpeg_scaled(f, d, &iw, &ih);
        if (img && (iw != w || ih != h)) {   /* crop box into the scaled image */
            cx = (int)((long)cx * iw / w); cw = (int)((long)cw * iw / w);
            cy = (int)((long)cy * ih / h); ch = (int)((long)ch * ih / h);
            if (cw < 1) cw = 1;
            if (ch < 1) ch = 1;
            if (cx + cw > iw) cx = iw - cw;
            if (cy + ch > ih) cy = ih - ch;
            w = iw; h = ih;
        }
    }
#endif
    if (!img) { rewind(f); img = stbi_load_from_file(f, &w, &h, &comp, req); }
    fclose(f);
    if (!img) return out->err;
    uint32_t *px = malloc((size_t)sw * (size_t)sh * 4);
    if (!px) { stbi_image_free(img); return out->err; }
    box_scale(img, w, req, cx, cy, cw, ch, px, sw, sh, matte, thumb);
    stbi_image_free(img);
    px = rotate(px, &sw, &sh, q);
    if (!px) return out->err;
    out->px = px; out->w = sw; out->h = sh; out->err = PHD_OK;
    return PHD_OK;
}
