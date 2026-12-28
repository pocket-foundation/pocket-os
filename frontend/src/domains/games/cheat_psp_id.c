/* SPDX-License-Identifier: AGPL-3.0-only */
/* Reads the disc id of a PSP game out of an .iso, .cso or .pbp: cheat codes fit
 * one release only, so the cheat list is chosen by it. Every size and offset
 * comes from the file and is checked. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/cheat_psp_id.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zlib.h>

#define SEC 2048
#define SFO_MAX (64 * 1024)
#define DIR_MAX (64 * 1024)

typedef struct {
    FILE    *fp;
    uint32_t blk;     /* .cso block size, 0 = plain file */
    uint32_t nblk;
    unsigned shift;
} img_t;

static uint32_t le16(const unsigned char *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const unsigned char *p) { return le16(p) | le16(p + 2) << 16; }

static int read_at(FILE *fp, uint64_t off, void *buf, size_t len) {
    return off < (uint64_t)1 << 40 && fseeko(fp, (off_t)off, SEEK_SET) == 0 && fread(buf, 1, len, fp) == len;
}

/* .cso: a table of block offsets, each block raw deflate or (top bit) stored. */
static int cso_block(img_t *im, uint32_t b, unsigned char *out) {
    unsigned char t[8];
    if (b >= im->nblk || !read_at(im->fp, 24 + (uint64_t)b * 4, t, 8)) return 0;
    uint32_t a = le32(t), e = le32(t + 4);
    uint64_t at = (uint64_t)(a & 0x7fffffffu) << im->shift, end = (uint64_t)(e & 0x7fffffffu) << im->shift;
    if (a & 0x80000000u) return read_at(im->fp, at, out, im->blk);
    if (end <= at || end - at > (uint64_t)im->blk * 2) return 0;
    size_t n = (size_t)(end - at);
    unsigned char *z = malloc(n);
    int ok = 0;
    if (z && read_at(im->fp, at, z, n)) {
        z_stream s;
        memset(&s, 0, sizeof(s));
        s.next_in = z; s.avail_in = (uInt)n; s.next_out = out; s.avail_out = im->blk;
        if (inflateInit2(&s, -15) == Z_OK) {
            int r = inflate(&s, Z_FINISH);
            ok = (r == Z_STREAM_END || r == Z_BUF_ERROR) && s.avail_out == 0;
            inflateEnd(&s);
        }
    }
    free(z);
    return ok;
}

static int img_read(img_t *im, uint64_t off, unsigned char *buf, size_t len) {
    if (!im->blk) return read_at(im->fp, off, buf, len);
    unsigned char *b = malloc(im->blk);
    int ok = b != NULL;
    while (ok && len > 0) {
        uint32_t in = (uint32_t)(off % im->blk);
        size_t n = im->blk - in < len ? im->blk - in : len;
        ok = off / im->blk < im->nblk && cso_block(im, (uint32_t)(off / im->blk), b);
        if (ok) memcpy(buf, b + in, n);
        buf += n; off += n; len -= n;
    }
    free(b);
    return ok;
}

/* From the first 24 bytes: packed or plain. 0 = packed in a way we do not know. */
static int img_kind(img_t *im, const unsigned char *h) {
    if (memcmp(h, "CISO", 4) != 0) return 1;
    im->blk = le32(h + 16); im->shift = h[21];
    uint64_t total = le32(h + 8) | (uint64_t)le32(h + 12) << 32;
    if (im->blk < 512 || im->blk > 1u << 20 || im->shift >= 16 || total / im->blk >= 0xffffffffu || h[20] >= 2) return 0;
    im->nblk = (uint32_t)(total / im->blk);
    return 1;
}

void *psp_img_open(const char *path) {
    unsigned char h[SEC];
    img_t *im = calloc(1, sizeof(*im));
    if (im && (im->fp = fopen(path, "rb")) && read_at(im->fp, 0, h, 40) && img_kind(im, h) && img_read(im, 16 * SEC, h, SEC) && memcmp(h + 1, "CD001", 5) == 0) return im;
    if (im) psp_img_close(im);
    return NULL;
}
int psp_img_read(void *im, unsigned long long off, void *buf, size_t len) { return img_read(im, off, buf, len); }
void psp_img_close(void *p) { img_t *im = p; if (im->fp) fclose(im->fp); free(im); }

/* One entry of an ISO 9660 directory: its sector and size. */
static int iso_find(img_t *im, uint32_t *lba, uint32_t *size, const char *name) {
    size_t n = *size < DIR_MAX ? *size : DIR_MAX, nl = strlen(name);
    unsigned char *d = malloc(n ? n : 1);
    int ok = 0;
    if (d && img_read(im, (uint64_t)*lba * SEC, d, n)) {
        for (size_t p = 0; p + 34 <= n; ) {
            size_t l = d[p], fl = d[p + 32];
            if (l == 0) { p = (p / SEC + 1) * SEC; continue; }   /* records never cross a sector */
            if (l < 34 || p + l > n || 33 + fl > l) break;
            const char *f = (const char *)d + p + 33;
            if (fl >= nl && strncasecmp(f, name, nl) == 0 && (fl == nl || f[nl] == ';')) {
                *lba = le32(d + p + 2); *size = le32(d + p + 10);
                ok = 1;
                break;
            }
            p += l;
        }
    }
    free(d);
    return ok;
}

static int sfo_id(const unsigned char *s, size_t n, char *out, size_t cap) {
    if (n < 20 || memcmp(s, "\0PSF", 4) != 0) return 0;
    uint64_t keys = le32(s + 8), data = le32(s + 12), cnt = le32(s + 16);
    for (uint64_t i = 0; i < cnt && 20 + (i + 1) * 16 <= n; ++i) {
        const unsigned char *e = s + 20 + i * 16;
        uint64_t k = keys + le16(e), v = data + le32(e + 12);
        if (k + 8 > n || memcmp(s + k, "DISC_ID", 8) != 0 || v + 9 > n) continue;
        const unsigned char *c = s + v;   /* "UCUS12345" */
        for (int j = 0; j < 9; ++j) if (j < 4 ? !isalpha(c[j]) : !isdigit(c[j])) return 0;
        snprintf(out, cap, "%c%c%c%c %.5s", tolower(c[0]), tolower(c[1]), tolower(c[2]), tolower(c[3]), (const char *)c + 4);
        return 1;
    }
    return 0;
}

int cheat_psp_id(const char *path, char *out, size_t cap) {
    unsigned char h[SEC];
    img_t im = {0};
    uint64_t at = 0;
    uint32_t lba, size = 0;
    int ok = 0;
    if (!path || !path[0] || !(im.fp = fopen(path, "rb"))) return 0;
    if (!read_at(im.fp, 0, h, 40)) { fclose(im.fp); return 0; }
    if (memcmp(h, "\0PBP", 4) == 0) {   /* PARAM.SFO is the first part, ICON0 the second */
        at = le32(h + 8);
        size = le32(h + 12) > at ? (uint32_t)(le32(h + 12) - at) : 0;
        ok = 1;
    } else {
        ok = img_kind(&im, h) && img_read(&im, 16 * SEC, h, SEC) && memcmp(h + 1, "CD001", 5) == 0;
        if (ok) {
            lba = le32(h + 156 + 2); size = le32(h + 156 + 10);
            ok = iso_find(&im, &lba, &size, "PSP_GAME") && iso_find(&im, &lba, &size, "PARAM.SFO");
            at = (uint64_t)lba * SEC;
        }
    }
    if (ok && size >= 20 && size <= SFO_MAX) {
        unsigned char *s = malloc(size);
        ok = s && img_read(&im, at, s, size) && sfo_id(s, size, out, cap);
        free(s);
    } else ok = 0;
    fclose(im.fp);
    return ok;
}
