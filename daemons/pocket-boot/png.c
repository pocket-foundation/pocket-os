/* SPDX-License-Identifier: AGPL-3.0-only */
/* Uncompressed (stored-deflate) RGB PNG writer for --dump-frames: no zlib needed. */
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc_tab[256];

static void crc_init(void) {
    for (uint32_t n = 0; n < 256; ++n) {
        uint32_t c = n;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_tab[n] = c;
    }
}

static uint32_t crc_upd(uint32_t c, const uint8_t *b, size_t n) {
    for (size_t i = 0; i < n; ++i) c = crc_tab[(c ^ b[i]) & 0xFF] ^ (c >> 8);
    return c;
}

static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

static void chunk(FILE *fp, const char *type, const uint8_t *data, uint32_t len) {
    uint8_t h[8];
    be32(h, len);
    memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, fp);
    if (len) fwrite(data, 1, len, fp);
    uint32_t c = crc_upd(0xFFFFFFFFu, (const uint8_t *)type, 4);
    c = crc_upd(c, data, len) ^ 0xFFFFFFFFu;
    be32(h, c);
    fwrite(h, 1, 4, fp);
}

int png_write_rgb(const char *path, const uint32_t *px, int w, int h, int stride_px) {
    static int inited;
    if (!inited) { crc_init(); inited = 1; }
    size_t raw_len = (size_t)h * (size_t)(1 + 3 * w);
    size_t nblk = (raw_len + 65534) / 65535;
    size_t z_len = 2 + raw_len + nblk * 5 + 4;
    uint8_t *raw = malloc(raw_len), *z = malloc(z_len);
    FILE *fp = (raw && z) ? fopen(path, "wb") : NULL;
    if (!fp) { free(raw); free(z); return -1; }
    uint8_t *q = raw;
    for (int y = 0; y < h; ++y) {
        *q++ = 0;
        const uint32_t *row = px + (size_t)y * (size_t)stride_px;
        for (int x = 0; x < w; ++x) { *q++ = (uint8_t)(row[x] >> 16); *q++ = (uint8_t)(row[x] >> 8); *q++ = (uint8_t)row[x]; }
    }
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw_len; ++i) { a = (a + raw[i]) % 65521u; b = (b + a) % 65521u; }
    uint8_t *o = z;
    *o++ = 0x78; *o++ = 0x01;
    for (size_t off = 0; off < raw_len; off += 65535) {
        size_t n = raw_len - off > 65535 ? 65535 : raw_len - off;
        *o++ = (off + n == raw_len) ? 1 : 0;
        *o++ = (uint8_t)n; *o++ = (uint8_t)(n >> 8); *o++ = (uint8_t)~n; *o++ = (uint8_t)(~n >> 8);
        memcpy(o, raw + off, n);
        o += n;
    }
    be32(o, (b << 16) | a);
    o += 4;
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    fwrite(sig, 1, 8, fp);
    uint8_t ihdr[13];
    be32(ihdr, (uint32_t)w); be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    chunk(fp, "IHDR", ihdr, 13);
    chunk(fp, "IDAT", z, (uint32_t)(o - z));
    chunk(fp, "IEND", NULL, 0);
    int rc = ferror(fp) ? -1 : 0;
    fclose(fp);
    free(raw); free(z);
    return rc;
}
