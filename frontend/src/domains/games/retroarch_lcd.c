/* SPDX-License-Identifier: AGPL-3.0-only */
/* Handheld screen looks as weight tables (retroarch_lcd.h). */
#include "domains/games/retroarch_lcd.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#if defined(__aarch64__) && !defined(RA_LCD_SCALAR)
#include <arm_neon.h>
#define LCD_NEON 1
#endif

#define ONE   128            /* weight 1.0 */
#define PH    64             /* steps inside a game pixel for the dot mask */
#define TAU   6.28318530718f

static struct {
    ra_shader_t s; unsigned w, h; int dw, dh, ok;
    int16_t cx[RA_LCD_MAX_W], cy[RA_LCD_MAX_W];       /* the game pixel under a screen pixel */
    uint8_t wx[3][RA_LCD_MAX_W * 4];                  /* left, middle, right; per colour, in memory order B G R A */
    uint8_t wy[RA_LCD_MAX_W][3];                      /* above, middle, below */
    uint8_t px[RA_LCD_MAX_W], py[RA_LCD_MAX_W];       /* place inside the game pixel, for the dot mask */
    uint8_t dot[PH][RA_LCD_MAX_W];                    /* the mask, one row per place */
} g;
static int g_green, g_colour;

int  ra_lcd_is(ra_shader_t s) { return s == RA_SHADER_DOT || s == RA_SHADER_RGB || s == RA_SHADER_FINE || s == RA_SHADER_GENTLE; }
void ra_lcd_reset(void) { g_green = 0; g_colour = 0; }

static uint8_t q(float v) { int i = (int)(v * ONE + 0.5f); return (uint8_t)(i < 0 ? 0 : i > 255 ? 255 : i); }

/* lcd-grid-v2: how much of a subpixel's soft bar (half width d) one screen pixel catches. */
static float smear_at(float z, const float c[7]) {
    float z2 = z * z, zn = z, r = 0;
    for (int i = 0; i < 7; ++i) { r += zn * c[i]; zn *= z2; }
    return r;
}
static float smear(float x, float dx, float d, const float c[7]) {
    float a = (x - dx * 0.5f) / d, b = (x + dx * 0.5f) / d;
    a = a < -1 ? -1 : a > 1 ? 1 : a;
    b = b < -1 ? -1 : b > 1 ? 1 : b;
    return d * (smear_at(b, c) - smear_at(a, c)) / dx;
}
static const float BAR_X[7] = {1.f, -2.f / 3, -1.f / 5, 4.f / 7, -1.f / 9, -2.f / 11, 1.f / 13};
static const float BAR_Y[7] = {1.f, 0.f, -4.f / 5, 2.f / 7, 4.f / 9, -4.f / 11, 1.f / 13};

/* The shader adds light; the tables work on the stored (gamma) values. The three taps share
 * the gamma'd sum, which is exact where neighbours are alike and wherever one tap rules. */
static void share(const float lin[3], float gain, float out[3]) {
    float sum = lin[0] + lin[1] + lin[2], k = sum > 1e-6f ? gain * powf(sum, 1 / 2.2f) / sum : 0;
    for (int i = 0; i < 3; ++i) out[i] = lin[i] * k;
}

/* How much of a screen pixel lies on the pixel before, on and after the one in its middle. */
static void cover(float u, float step, float out[3]) {
    float c = floorf(u), lo = u - step / 2, hi = u + step / 2;
    out[0] = lo < c ? (c - lo) / step : 0;
    out[2] = hi > c + 1 ? (hi - c - 1) / step : 0;
    out[1] = 1 - out[0] - out[2];
}

/* dot: light falls off with the distance from the middle of a dot. */
static float glow(float dx, float dy) { return expf(-2.4f * sqrtf(dx * dx + dy * dy)); }
static float dot_at(float fx, float fy) {
    float s = 0;
    for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) s += glow(fx - 0.5f - i, fy - 0.5f - j);
    return 0.65f * s + 0.35f * 1.2f * glow(fx - 0.5f, fy - 0.5f);
}
static void dot_taps(float f, float out[3]) {   /* the bleed along one axis, summing to 1 */
    float sum = 0;
    for (int i = 0; i < 3; ++i) {
        out[i] = 0;
        for (int j = -4; j <= 4; ++j) {
            float dy = (float)j / 8;
            out[i] += (i == 1 ? 1.07f : 0.65f) * glow(f - 0.5f - (float)(i - 1), dy);
        }
        sum += out[i];
    }
    for (int i = 0; i < 3; ++i) out[i] /= sum;
}

/* gentle: the edge of a game pixel is GENTLE darker than its middle, averaged over the screen
 * pixel, so the grid stays even when a game pixel is not a whole number of screen pixels. */
#define GENTLE 0.14f
static float gentle_at(float u, float step) {
    float s = 0;
    for (int i = 0; i < 16; ++i) {
        float p = u + step * (((float)i + 0.5f) / 16 - 0.5f), e = 2 * (p - floorf(p)) - 1;
        s += e * e * e * e;
    }
    return 1 - GENTLE * s / 16;
}

static void axis_x(int x, float u, float step) {
    float t[3], c[3];
    static const float phase[3] = {0.25f, 0.25f - 1.f / 3, 0.25f - 2.f / 3};   /* lcd3x: r, g, b */
    float f = u - floorf(u);
    if (g.s == RA_SHADER_DOT) dot_taps(f, t);
    else cover(u, step, t);
    for (int k = 0; k < 3; ++k) {   /* k: 0 r, 1 g, 2 b */
        float m = 1;
        if (g.s == RA_SHADER_GENTLE) m = gentle_at(u, step);
        if (g.s == RA_SHADER_FINE) m = (6 + sinf(TAU * (u + phase[k]))) / 7;
        for (int i = 0; i < 3; ++i) c[i] = t[i] * m;
        if (g.s == RA_SHADER_RGB) {
            float lin[3];
            for (int i = 0; i < 3; ++i) lin[i] = smear((f - 0.5f - (float)(i - 1)) * 3 + (float)(1 - k), step * 3, 1.5f, BAR_X);
            share(lin, 1, c);
        }
        for (int i = 0; i < 3; ++i) g.wx[i][x * 4 + 2 - k] = q(c[i]);
    }
}

static void axis_y(int y, float v, float step) {
    float t[3], f = v - floorf(v);
    if (g.s == RA_SHADER_DOT) dot_taps(f, t);
    else if (g.s == RA_SHADER_FINE || g.s == RA_SHADER_GENTLE) {
        cover(v, step, t);
        float m = g.s == RA_SHADER_FINE ? (24 + sinf(TAU * v)) / 25 : gentle_at(v, step);
        for (int i = 0; i < 3; ++i) t[i] *= m;
    } else {
        float lin[3];
        for (int i = 0; i < 3; ++i) lin[i] = smear(f - 0.5f - (float)(i - 1), step, 0.63f, BAR_Y);
        share(lin, 1.5f * 0.75f, t);   /* the preset's gain times its subpixel strength */
    }
    for (int i = 0; i < 3; ++i) g.wy[y][i] = q(t[i]);
}

int ra_lcd_setup(ra_shader_t s, unsigned w, unsigned h, int dw, int dh) {
    if (g.ok && g.s == s && g.w == w && g.h == h && g.dw == dw && g.dh == dh) return 1;
    g.ok = 0;
    if (!ra_lcd_is(s) || !w || !h || w > RA_LCD_MAX_W || dw <= 0 || dh <= 0 || dw > RA_LCD_MAX_W || dh > RA_LCD_MAX_W) return 0;
    g.s = s; g.w = w; g.h = h; g.dw = dw; g.dh = dh;
    memset(g.wx, 0, sizeof(g.wx));
    float sx = (float)w / (float)dw, sy = (float)h / (float)dh;
    for (int x = 0; x < dw; ++x) {
        float u = ((float)x + 0.5f) * sx;
        g.cx[x] = (int16_t)u; g.px[x] = (uint8_t)((u - floorf(u)) * PH);
        axis_x(x, u, sx);
    }
    for (int y = 0; y < dh; ++y) {
        float v = ((float)y + 0.5f) * sy;
        g.cy[y] = (int16_t)v; g.py[y] = (uint8_t)((v - floorf(v)) * PH);
        axis_y(y, v, sy);
    }
    if (s == RA_SHADER_DOT) {
        static uint8_t m[PH][PH];
        if (!m[0][0])
            for (int j = 0; j < PH; ++j) for (int i = 0; i < PH; ++i) m[j][i] = q(dot_at((i + 0.5f) / PH, (j + 0.5f) / PH));
        for (int j = 0; j < PH; ++j) for (int x = 0; x < dw; ++x) g.dot[j][x] = m[j][g.px[x]];
    }
    g.ok = 1;
    return 1;
}

static int is_grey(uint32_t p) {
    int r = (p >> 16) & 0xFF, gr = (p >> 8) & 0xFF, b = p & 0xFF;
    return abs(r - gr) <= 12 && abs(gr - b) <= 12 && abs(r - b) <= 12;
}

void ra_lcd_frame(const uint32_t *src, unsigned w, unsigned h, int green) {
    if (green && !g_colour)   /* one coloured pixel: a colour game, or a palette was chosen */
        for (size_t i = 0, n = (size_t)w * h; i < n; ++i) if (!is_grey(src[i])) { g_colour = 1; break; }
    g_green = green && !g_colour;
}

void ra_lcd_begin(ra_lcd_lines_t *l) { l->have[0] = l->have[1] = l->have[2] = -1; }

/* One source row stretched to the screen's width, with the horizontal weights. */
static void stretch(const uint32_t *row, unsigned w, uint32_t *out) {
    static const uint32_t dmg[4] = {0xFF192908u, 0xFF294221u, 0xFF4A6B31u, 0xFF8CA54Au};   /* mGBA "DMG Green" */
    uint32_t s[RA_LCD_MAX_W + 2], t[3][RA_LCD_MAX_W];
    if (g_green) for (unsigned x = 0; x < w; ++x) s[x + 1] = dmg[((row[x] >> 8) & 0xFF) >> 6];
    else memcpy(s + 1, row, (size_t)w * 4);
    s[0] = s[1]; s[w + 1] = s[w];
    for (int x = 0; x < g.dw; ++x) { const uint32_t *p = s + g.cx[x]; t[0][x] = p[0]; t[1][x] = p[1]; t[2][x] = p[2]; }
    int x = 0;
#ifdef LCD_NEON
    for (; x + 4 <= g.dw; x += 4) {
        uint16x8_t lo = vdupq_n_u16(0), hi = lo;
        for (int i = 0; i < 3; ++i) {
            uint8x16_t p = vld1q_u8((const uint8_t *)(t[i] + x)), k = vld1q_u8(g.wx[i] + x * 4);
            lo = vmlal_u8(lo, vget_low_u8(p), vget_low_u8(k)); hi = vmlal_high_u8(hi, p, k);
        }
        vst1q_u8((uint8_t *)(out + x), vcombine_u8(vqrshrn_n_u16(lo, 7), vqrshrn_n_u16(hi, 7)));
    }
#endif
    for (; x < g.dw; ++x) {
        uint32_t o = 0;
        for (int c = 0; c < 3; ++c) {
            unsigned a = ONE / 2;
            for (int i = 0; i < 3; ++i) a += ((t[i][x] >> (c * 8)) & 0xFF) * g.wx[i][x * 4 + c];
            a >>= 7;
            o |= (a > 255 ? 255 : a) << (c * 8);
        }
        out[x] = o;
    }
}

void ra_lcd_row(const uint32_t *src, unsigned w, unsigned h, int y, uint32_t *out, ra_lcd_lines_t *l) {
    const uint32_t *in[3];
    unsigned k[3];
    int n = 0;
    for (int i = 0; i < 3; ++i) {
        if (!g.wy[y][i]) continue;
        int sy = g.cy[y] + i - 1;
        sy = sy < 0 ? 0 : sy >= (int)h ? (int)h - 1 : sy;
        if (l->have[sy % 3] != sy) { stretch(src + (size_t)sy * w, w, l->px[sy % 3]); l->have[sy % 3] = sy; }
        in[n] = l->px[sy % 3]; k[n++] = g.wy[y][i];
    }
    const uint8_t *dot = g.s == RA_SHADER_DOT ? g.dot[g.py[y]] : NULL;
    int x = 0;
#ifdef LCD_NEON
    static const uint8_t spread[16] = {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3};
    const uint8x16_t sp = vld1q_u8(spread), al = vreinterpretq_u8_u32(vdupq_n_u32(0xFF000000u));
    for (; x + 4 <= g.dw; x += 4) {
        uint16x8_t lo = vdupq_n_u16(0), hi = lo;
        for (int i = 0; i < n; ++i) {
            uint8x16_t p = vld1q_u8((const uint8_t *)(in[i] + x)), kk = vdupq_n_u8((uint8_t)k[i]);
            lo = vmlal_u8(lo, vget_low_u8(p), vget_low_u8(kk)); hi = vmlal_high_u8(hi, p, kk);
        }
        uint8x16_t v = vcombine_u8(vqrshrn_n_u16(lo, 7), vqrshrn_n_u16(hi, 7));
        if (dot) {
            uint32_t four; memcpy(&four, dot + x, 4);
            uint8x16_t m = vqtbl1q_u8(vreinterpretq_u8_u32(vdupq_n_u32(four)), sp);
            v = vcombine_u8(vqrshrn_n_u16(vmull_u8(vget_low_u8(v), vget_low_u8(m)), 7), vqrshrn_n_u16(vmull_high_u8(v, m), 7));
        }
        vst1q_u8((uint8_t *)(out + x), vorrq_u8(v, al));
    }
#endif
    for (; x < g.dw; ++x) {
        uint32_t o = 0xFF000000u;
        for (int c = 0; c < 3; ++c) {
            unsigned a = ONE / 2;
            for (int i = 0; i < n; ++i) a += ((in[i][x] >> (c * 8)) & 0xFF) * k[i];
            a >>= 7; if (a > 255) a = 255;
            if (dot) { a = (a * dot[x] + ONE / 2) >> 7; if (a > 255) a = 255; }
            o |= a << (c * 8);
        }
        out[x] = o;
    }
}
