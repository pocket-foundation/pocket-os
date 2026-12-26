/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/png_write.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

/* Chunk at out: length, type, data (already in place at out + 8), CRC. */
static size_t chunk(uint8_t *out, const char type[4], size_t len) {
    be32(out, (uint32_t)len);
    memcpy(out + 4, type, 4);
    uLong crc = crc32(0L, out + 4, (uInt)(len + 4));
    be32(out + 8 + len, (uint32_t)crc);
    return len + 12;
}

uint8_t *png_encode_rgb(const uint8_t *rgb, int w, int h, int level, size_t *out_len) {
    if (!rgb || w <= 0 || h <= 0 || w > 16384 || h > 16384 || !out_len) return NULL;
    size_t row = (size_t)w * 3, raw_n = (row + 1) * (size_t)h;
    uint8_t *raw = malloc(raw_n);
    if (!raw) return NULL;
    for (int y = 0; y < h; ++y) {   /* filter 1 (Sub): flat UI turns into long zero runs */
        const uint8_t *s = rgb + (size_t)y * row;
        uint8_t *d = raw + (size_t)y * (row + 1);
        d[0] = 1;
        memcpy(d + 1, s, 3);
        for (size_t i = 3; i < row; ++i) d[1 + i] = (uint8_t)(s[i] - s[i - 3]);
    }
    uLong zcap = compressBound((uLong)raw_n);
    size_t cap = 8 + 25 + 12 + (size_t)zcap + 12;
    uint8_t *png = malloc(cap);
    if (!png) { free(raw); return NULL; }
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    memcpy(png, sig, 8);
    size_t n = 8;
    uint8_t *ih = png + n + 8;
    be32(ih, (uint32_t)w); be32(ih + 4, (uint32_t)h);
    ih[8] = 8; ih[9] = 2; ih[10] = 0; ih[11] = 0; ih[12] = 0;   /* 8-bit, RGB, deflate, filter set 0, no interlace */
    n += chunk(png + n, "IHDR", 13);
    uLongf zn = zcap;
    int rc = compress2(png + n + 8, &zn, raw, (uLong)raw_n, level < 0 || level > 9 ? Z_DEFAULT_COMPRESSION : level);
    free(raw);
    if (rc != Z_OK) { free(png); return NULL; }
    n += chunk(png + n, "IDAT", (size_t)zn);
    n += chunk(png + n, "IEND", 0);
    *out_len = n;
    return png;
}

int png_write_rgb(const char *path, const uint8_t *rgb, int w, int h, int level) {
    if (!path || !path[0]) return -1;
    size_t len = 0;
    uint8_t *png = png_encode_rgb(rgb, w, h, level, &len);
    if (!png) return -1;
    char tmp[1100];
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) { free(png); return -1; }
    FILE *f = fopen(tmp, "wb");
    int ok = f && fwrite(png, 1, len, f) == len;
    if (f && fclose(f) != 0) ok = 0;
    free(png);
    if (!ok || rename(tmp, path) != 0) { remove(tmp); return -1; }
    return 0;
}
