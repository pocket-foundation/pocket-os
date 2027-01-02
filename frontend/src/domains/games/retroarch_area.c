/* SPDX-License-Identifier: AGPL-3.0-only */
/* Enlarging by 1.75, 3.5 and the like with pixels of even width (retroarch_area.h). */
#include "domains/games/retroarch_area.h"
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

int ra_area_pos(int i, int n, int m, unsigned *f) {
    int p = i * m / n, over = (i + 1) * m - (p + 1) * n;   /* in n-ths of a picture pixel */
    *f = over > 0 && p + 1 < m ? (unsigned)((over * 128 + m / 2) / m) : 0;
    return p;
}

static uint32_t mix(uint32_t a, uint32_t b, uint32_t f) {
    uint32_t rb = ((a & 0xFF00FFu) * (128 - f) + (b & 0xFF00FFu) * f) >> 7 & 0xFF00FFu;
    uint32_t g = ((a & 0x00FF00u) * (128 - f) + (b & 0x00FF00u) * f) >> 7 & 0x00FF00u;
    return 0xFF000000u | rb | g;
}

void ra_area_mix(uint32_t *d, const uint32_t *a, const uint32_t *b, int n, unsigned f) {
    int x = 0;
#ifdef __ARM_NEON
    const uint8x8_t fa = vdup_n_u8((uint8_t)(128 - f)), fb = vdup_n_u8((uint8_t)f);
    const uint32x4_t top = vdupq_n_u32(0xFF000000u);
    for (; x + 4 <= n; x += 4) {
        uint8x16_t p = vld1q_u8((const uint8_t *)(a + x)), q = vld1q_u8((const uint8_t *)(b + x));
        uint8x8_t lo = vshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(p), fa), vget_low_u8(q), fb), 7);
        uint8x8_t hi = vshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(p), fa), vget_high_u8(q), fb), 7);
        vst1q_u32(d + x, vorrq_u32(vreinterpretq_u32_u8(vcombine_u8(lo, hi)), top));
    }
#endif
    for (; x < n; ++x) d[x] = mix(a[x], b[x], f);
}

#ifdef __ARM_NEON
static uint32x4_t mix4(uint32x4_t a, uint32x4_t b, uint8x16_t f) {
    uint8x16_t p = vreinterpretq_u8_u32(a), q = vreinterpretq_u8_u32(b), e = vsubq_u8(vdupq_n_u8(128), f);
    uint8x8_t lo = vshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(p), vget_low_u8(e)), vget_low_u8(q), vget_low_u8(f)), 7);
    uint8x8_t hi = vshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(p), vget_high_u8(e)), vget_high_u8(q), vget_high_u8(f)), 7);
    return vorrq_u32(vreinterpretq_u32_u8(vcombine_u8(lo, hi)), vdupq_n_u32(0xFF000000u));
}
#endif

void ra_area_row(uint32_t *d, const uint32_t *s, int n, int m) {
    int x = 0;
#ifdef __ARM_NEON
    /* Seven at a time; the eighth written is overwritten by the next seven, the last ones are done below. */
    if (n * 4 == m * 7) {          /* 4 become 7: a, ab, b, bc, c, cd, d */
        static const uint32_t F0[4] = {0, 0x20202020u, 0, 0x40404040u}, F1[4] = {0, 0x60606060u, 0, 0};
        const uint8x16_t f0 = vreinterpretq_u8_u32(vld1q_u32(F0)), f1 = vreinterpretq_u8_u32(vld1q_u32(F1));
        for (; x + 8 <= n; x += 7, s += 4) {
            uint32x4_t p = vld1q_u32(s);
            uint32x4x2_t z = vzipq_u32(p, p);
            vst1q_u32(d + x, mix4(z.val[0], vextq_u32(z.val[0], z.val[1], 1), f0));
            vst1q_u32(d + x + 4, mix4(z.val[1], vextq_u32(z.val[1], z.val[1], 1), f1));
        }
        s -= x / 7 * 4;
    } else if (n * 2 == m * 7) {   /* 2 become 7: a, a, a, ab, b, b, b */
        static const uint32_t F0[4] = {0, 0, 0, 0x40404040u};
        const uint8x16_t f0 = vreinterpretq_u8_u32(vld1q_u32(F0)), none = vdupq_n_u8(0);
        for (; x + 8 <= n; x += 7, s += 2) {
            uint32x4_t a = vdupq_n_u32(s[0]), b = vdupq_n_u32(s[1]);
            vst1q_u32(d + x, mix4(a, b, f0)); vst1q_u32(d + x + 4, mix4(b, b, none));
        }
        s -= x / 7 * 2;
    }
#endif
    for (; x < n; ++x) {
        unsigned f;
        int i = ra_area_pos(x, n, m, &f);
        d[x] = f ? mix(s[i], s[i + 1], f) : s[i] | 0xFF000000u;
    }
}
