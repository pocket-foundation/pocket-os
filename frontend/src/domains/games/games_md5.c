/* SPDX-License-Identifier: AGPL-3.0-only */
/* Plain RFC 1321 MD5, streaming a file in 16 KiB chunks. */
#include "domains/games/games_md5.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint32_t h[4]; uint64_t len; uint8_t buf[64]; size_t n; } md5_t;

static const uint32_t K[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
};
static const uint8_t S[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21,
};

static void block(md5_t *m, const uint8_t *p) {
    uint32_t w[16], a = m->h[0], b = m->h[1], c = m->h[2], d = m->h[3];
    for (int i = 0; i < 16; ++i)
        w[i] = (uint32_t)p[i * 4] | (uint32_t)p[i * 4 + 1] << 8 | (uint32_t)p[i * 4 + 2] << 16 | (uint32_t)p[i * 4 + 3] << 24;
    for (int i = 0; i < 64; ++i) {
        uint32_t f; int g;
        if (i < 16)      { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
        else if (i < 48) { f = b ^ c ^ d;          g = (3 * i + 5) & 15; }
        else             { f = c ^ (b | ~d);       g = (7 * i) & 15; }
        uint32_t t = d; d = c; c = b;
        uint32_t x = a + f + K[i] + w[g];
        b = b + ((x << S[i]) | (x >> (32 - S[i])));
        a = t;
    }
    m->h[0] += a; m->h[1] += b; m->h[2] += c; m->h[3] += d;
}

static void update(md5_t *m, const uint8_t *p, size_t n) {
    m->len += n;
    while (n > 0) {
        size_t k = 64 - m->n; if (k > n) k = n;
        memcpy(m->buf + m->n, p, k); m->n += k; p += k; n -= k;
        if (m->n == 64) { block(m, m->buf); m->n = 0; }
    }
}

int games_md5_file(const char *path, char out[33]) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    md5_t m = {{0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476}, 0, {0}, 0};
    static uint8_t chunk[16384];
    size_t got;
    while ((got = fread(chunk, 1, sizeof(chunk), fp)) > 0) update(&m, chunk, got);
    int err = ferror(fp);
    fclose(fp);
    if (err) return -1;
    uint64_t bits = m.len * 8;
    uint8_t pad = 0x80, z = 0, lb[8];
    update(&m, &pad, 1);
    while (m.n != 56) update(&m, &z, 1);
    for (int i = 0; i < 8; ++i) lb[i] = (uint8_t)(bits >> (8 * i));
    update(&m, lb, 8);
    static const char hx[] = "0123456789abcdef";
    for (int i = 0; i < 16; ++i) {
        uint8_t v = (uint8_t)(m.h[i / 4] >> (8 * (i % 4)));
        out[i * 2] = hx[v >> 4]; out[i * 2 + 1] = hx[v & 15];
    }
    out[32] = '\0';
    return 0;
}
