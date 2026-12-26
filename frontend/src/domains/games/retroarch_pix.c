/* SPDX-License-Identifier: AGPL-3.0-only */
/* Core pixel formats to the UI's 0xFFRRGGBB, a row at a time (retroarch_pix.h). */
#include "domains/games/retroarch_pix.h"
#include "domains/games/retroarch_abi.h"

#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

#define MAX_ROW 2048

static uint32_t px16(unsigned p, int g6) {
    uint32_t r = g6 ? p >> 11 : (p >> 10) & 31u, b = p & 31u;
    uint32_t g = g6 ? ((p >> 5) & 63u) << 2 | ((p >> 5) & 63u) >> 4 : ((p >> 5) & 31u) << 3 | ((p >> 5) & 31u) >> 2;
    return 0xFF000000u | (r << 3 | r >> 2) << 16 | g << 8 | (b << 3 | b >> 2);
}

static void row16(uint32_t *d, const uint16_t *s, unsigned n, int g6) {
    unsigned x = 0;
#ifdef __ARM_NEON
    const uint8x8_t ff = vdup_n_u8(255), hi5 = vdup_n_u8(0xF8), hi6 = vdup_n_u8(0xFC);
    for (; x + 8 <= n; x += 8) {
        uint16x8_t p = vld1q_u16(s + x), t = g6 ? p : vshlq_n_u16(p, 1);   /* t: red in the top bits */
        uint8x8_t r = vand_u8(vshrn_n_u16(t, 8), hi5), b = vmovn_u16(vshlq_n_u16(p, 3));
        uint8x8_t g = vand_u8(vshrn_n_u16(t, 3), g6 ? hi6 : hi5);
        uint8x8x4_t o;
        o.val[0] = vsri_n_u8(b, b, 5);
        o.val[1] = g6 ? vsri_n_u8(g, g, 6) : vsri_n_u8(g, g, 5);
        o.val[2] = vsri_n_u8(r, r, 5);
        o.val[3] = ff;
        vst4_u8((uint8_t *)(d + x), o);
    }
#endif
    for (; x < n; ++x) d[x] = px16(s[x], g6);
}

static void row(uint32_t *d, const uint8_t *s, unsigned n, int fmt) {
    if (fmt != RETRO_PIXEL_FORMAT_XRGB8888) { row16(d, (const uint16_t *)(const void *)s, n, fmt == RETRO_PIXEL_FORMAT_RGB565); return; }
    const uint32_t *p = (const uint32_t *)(const void *)s;
    for (unsigned x = 0; x < n; ++x) d[x] = 0xFF000000u | p[x];
}

void ra_pix_frame(uint32_t *dst, const void *src, unsigned w, unsigned h, size_t pitch, int fmt, unsigned rot) {
    const uint8_t *s = (const uint8_t *)src;
    if (rot == 0) {
        for (unsigned y = 0; y < h; ++y) row(dst + (size_t)y * w, s + y * pitch, w, fmt);
        return;
    }
    if (w > MAX_ROW) return;
    uint32_t line[MAX_ROW];
    for (unsigned y = 0; y < h; ++y) {
        row(line, s + y * pitch, w, fmt);
        if (rot == 2) { uint32_t *d = dst + (size_t)(h - 1 - y) * w; for (unsigned x = 0; x < w; ++x) d[w - 1 - x] = line[x]; }
        else if (rot == 1) for (unsigned x = 0; x < w; ++x) dst[(size_t)(w - 1 - x) * h + y] = line[x];
        else for (unsigned x = 0; x < w; ++x) dst[(size_t)x * h + (h - 1 - y)] = line[x];
    }
}
