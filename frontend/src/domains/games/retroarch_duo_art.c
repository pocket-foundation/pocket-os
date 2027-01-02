/* SPDX-License-Identifier: AGPL-3.0-only */
/* The strip beside a game with two screens, and its pen (retroarch_duo_art.h). Always the dark palette: it stands beside
 * a game, not on a page. */
#include "domains/games/retroarch_duo_art.h"
#include "domains/games/games_mark_dots.h"
#include "core/fun.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define COLS 9
#define ROWS 7
#define P    12      /* from dot to dot */
#define GX   10
#define CHIP_Y 572   /* the middle of the key */
#define WORD_H 28

static const SDL_Color OFF = {0x3A, 0x3C, 0x3F, 255}, TILE = {0x2C, 0x2E, 0x31, 255};
static const int GY[2] = {291, 393};

enum { W_TOP, W_BOTTOM, W_L2, W_F2, W_R2, W_TAP, W_HOLD, W_AIM, W_TOUCH, W_LET, W_BACK, W_PEN, W_BELOW, WORDS };
static const struct { const char *s; int px, style; } WORD[WORDS] = {
    {"Top", 20, FONT_SEMIBOLD}, {"Bottom", 20, FONT_SEMIBOLD}, {"L2", 17, FONT_BOLD}, {"F2", 17, FONT_BOLD}, {"R2", 17, FONT_BOLD},
    {"Tap: switch", 18, FONT_MEDIUM}, {"Hold: look", 18, FONT_MEDIUM}, {"Stick: aim", 18, FONT_MEDIUM}, {"R2: touch", 18, FONT_MEDIUM},
    {"Let go", 18, FONT_MEDIUM}, {"to return", 18, FONT_MEDIUM}, {"The pen is", 18, FONT_MEDIUM}, {"down there", 18, FONT_MEDIUM}};
static uint8_t  g_word[WORDS][WORD_H][DUO_X];   /* how much of each pixel a letter covers */
static int      g_words;
static uint32_t g_strip[DUO_FH][DUO_X];
static SDL_Color g_color[2 * ROWS * COLS];
static uint32_t g_pen[2][DUO_PEN * DUO_PEN];

void ra_duo_words(font_ctx_t *font, SDL_Renderer *r) {
    if (g_words || !ra_duo_on() || !font || !r) return;
    fun_target_t sv;
    SDL_Texture *t = fun_target_begin(r, DUO_X, WORDS * WORD_H, (SDL_Color){0, 0, 0, 255}, &sv);
    if (!t) { g_words = -1; return; }
    for (int i = 0; i < WORDS; ++i)
        font_draw_center(font, r, WORD[i].s, DUO_X / 2, i * WORD_H + (WORD_H - WORD[i].px) / 2, WORD[i].px, WORD[i].style, (SDL_Color){255, 255, 255, 255});
    uint32_t *px = malloc(sizeof(uint32_t) * DUO_X * WORD_H * WORDS);
    g_words = px && SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, px, DUO_X * 4) == 0 ? 1 : -1;
    for (int i = 0; g_words > 0 && i < DUO_X * WORD_H * WORDS; ++i) ((uint8_t *)g_word)[i] = (uint8_t)(px[i] & 255);
    free(px);
    fun_target_end(r, &sv);
    SDL_DestroyTexture(t);
}

static uint32_t over(uint32_t a, SDL_Color c, int k) {   /* k of 256 */
    uint32_t o = 0xFF000000u;
    const int s[3] = {c.r, c.g, c.b};
    for (int i = 0; i < 3; ++i) { int sh = 16 - 8 * i, b = (int)(a >> sh & 255); o |= (uint32_t)(b + (s[i] - b) * k / 256) << sh; }
    return o;
}
static SDL_Color mix(SDL_Color a, SDL_Color b, float t) {
    return (SDL_Color){(Uint8)((float)a.r + ((float)b.r - (float)a.r) * t), (Uint8)((float)a.g + ((float)b.g - (float)a.g) * t), (Uint8)((float)a.b + ((float)b.b - (float)a.b) * t), 255};
}

static float cover(float d) { return d <= 0 ? 0 : d >= 1 ? 1 : d; }

static void disc(float cx, float cy, float d, SDL_Color c) {
    for (int y = (int)(cy - d / 2 - 1); y <= (int)(cy + d / 2 + 1); ++y)
        for (int x = (int)(cx - d / 2 - 1); x <= (int)(cx + d / 2 + 1); ++x)
            if (x >= 0 && y >= 0 && x < DUO_X && y < DUO_FH)
                g_strip[y][x] = over(g_strip[y][x], c, (int)(256 * cover(d / 2 + 0.5f - hypotf((float)x + 0.5f - cx, (float)y + 0.5f - cy))));
}

static void word(int w, int cy, SDL_Color c) {
    for (int y = 0; g_words > 0 && y < WORD_H; ++y)
        for (int x = 0; x < DUO_X; ++x)
            if (g_word[w][y][x]) { uint32_t *p = &g_strip[cy - WORD_H / 2 + y][x]; *p = over(*p, c, g_word[w][y][x] + 1); }
}

static void key(int w, int lit) {
    enum { KW = 42, KH = 36, RAD = 12 };
    int x0 = (DUO_X - KW) / 2, y0 = CHIP_Y - KH / 2;
    for (int y = 0; y < KH; ++y)
        for (int x = 0; x < KW; ++x) {
            float dx = fmaxf(0, fmaxf((float)RAD - (float)x - 0.5f, (float)x + 0.5f - (KW - RAD))), dy = fmaxf(0, fmaxf((float)RAD - (float)y - 0.5f, (float)y + 0.5f - (KH - RAD)));
            uint32_t *p = &g_strip[y0 + y][x0 + x];
            *p = over(*p, lit ? GMK_CREAM : TILE, (int)(256 * cover(RAD + 0.5f - hypotf(dx, dy))));
        }
    word(w, CHIP_Y, lit ? GMK_ON : GMK_INK);
}

/* Every dot is the colour of its place in the game's picture: 16 points of it, averaged. */
static void sample(const uint32_t *src, unsigned w, unsigned h) {
    for (int i = 0; i < 2 * ROWS * COLS; ++i) {
        unsigned x0 = (unsigned)(i % COLS), y0 = (unsigned)(i / COLS), r = 0, g = 0, b = 0;
        for (unsigned k = 0; k < 16; ++k) {
            uint32_t p = src[(size_t)((8 * y0 + 2 * (k / 4) + 1) * h / (16 * ROWS)) * w + (8 * x0 + 2 * (k % 4) + 1) * w / (8 * COLS)];
            r += p >> 16 & 255; g += p >> 8 & 255; b += p & 255;
        }
        g_color[i] = (SDL_Color){(Uint8)(r / 16), (Uint8)(g / 16), (Uint8)(b / 16), 255};
    }
}

/* The two screens in dots, lit as far as the panel shows them. A dark place stays a grey dot. */
static void dots(const duo_look_t *l, int pen) {
    static uint16_t part[P][P];   /* how much of each pixel a dot covers */
    float c = l->cam, way = c * DUO_WAY;
    if (!part[P / 2][P / 2])
        for (int i = 0; i < P * P; ++i) part[i / P][i % P] = (uint16_t)(256 * cover(9.6f / 2 + 0.5f - hypotf((float)(i % P) + 0.5f - P / 2, (float)(i / P) + 0.5f - P / 2)));
    for (int y = DUO_DOTS_Y0; y < DUO_DOTS_Y1; ++y) for (int x = 0; x < DUO_X; ++x) g_strip[y][x] = 0xFF000000u;
    for (int i = 0; i < 2 * ROWS * COLS; ++i) {
        int s = i >= ROWS * COLS, j = i / COLS - s * ROWS, x0 = GX + i % COLS * P, y0 = GY[s] + j * P;
        float bright = DUO_PEEK + (1 - DUO_PEEK) * (s ? c : 1 - c), one = (float)DUO_H / ROWS;
        float see = s ? (DUO_FH + way - DUO_H - DUO_GAP - (float)j * one) / one : ((float)(j + 1) * one - way) / one;
        SDL_Color v = g_color[i];
        v = (SDL_Color){v.r > OFF.r ? v.r : OFF.r, v.g > OFF.g ? v.g : OFF.g, v.b > OFF.b ? v.b : OFF.b, 255};
        v = mix(OFF, v, 0.45f + 0.55f * cover(see) * (bright - 0.2f) / 0.8f);
        for (int k = 0; k < P * P; ++k) if (part[k / P][k % P]) g_strip[y0 + k / P][x0 + k % P] = over(0xFF000000u, v, part[k / P][k % P]);
    }
    if (pen < 0) return;
    float x = GX + ((float)(pen % COLS) + 0.5f) * P, y = (float)GY[1] + ((float)(pen / COLS) + 0.5f) * P;
    disc(x, y, 16, (SDL_Color){0, 0, 0, 255});   /* it stands out on any colour */
    disc(x, y, 11.5f, GMK_LIVE);
}

static void paint(const duo_look_t *l) {
    float c = l->cam;
    for (int i = 0; i < DUO_X * DUO_FH; ++i) ((uint32_t *)g_strip)[i] = 0xFF000000u;
    word(W_TOP, 265, mix(GMK_MUTED, GMK_INK, 1 - c));
    word(W_BOTTOM, 504, mix(GMK_MUTED, GMK_INK, c));
    static const signed char SAY[5][2] = {{-1, -1}, {W_TAP, W_HOLD}, {W_AIM, W_TOUCH}, {W_LET, W_BACK}, {W_PEN, W_BELOW}};
    if (l->key || l->say) key(l->say == DUO_SAY_PEN ? W_R2 : l->f2 ? W_F2 : W_L2, l->key || l->say == DUO_SAY_BELOW);
    if (l->say) { word(SAY[l->say][0], CHIP_Y + 40, GMK_INK); word(SAY[l->say][1], CHIP_Y + 65, GMK_INK); }
}

const uint32_t *ra_duo_strip(const duo_look_t *l, const uint32_t *src, unsigned w, unsigned h, unsigned *all, unsigned *some) {
    static int was[5] = {-1, 0, 0, 0, 0}, pen_was = -1;
    static unsigned n_all, n_some;
    int pen = -1;
    if (l->pen) {
        int i = (int)(l->px / 256 * COLS), j = (int)(l->py / 192 * ROWS);
        pen = (i < 0 ? 0 : i >= COLS ? COLS - 1 : i) + COLS * (j < 0 ? 0 : j >= ROWS ? ROWS - 1 : j);
    }
    int now[5] = {(int)(l->cam * 1000), l->key, l->say, g_words, l->f2}, whole = memcmp(was, now, sizeof(now)) != 0;
    if (whole) { memcpy(was, now, sizeof(now)); paint(l); ++n_all; }
    if (src) sample(src, w, h);
    if (whole || src || pen != pen_was) { dots(l, pen); pen_was = pen; ++n_some; }
    *all = n_all; *some = n_some;
    return &g_strip[0][0];
}

/* Four cream dots around an orange one, each with a dark rim: seen on any picture. Touching, they close in. */
const uint32_t *ra_duo_pen(int down) {
    uint32_t *out = g_pen[down != 0];
    if (out[DUO_PEN * DUO_PEN / 2 + DUO_PEN / 2]) return out;
    const float q = down ? 12 : 21, d = down ? 11 : 10, mid = down ? 24 : 18, dot = down ? 15 : 10;
    for (int y = 0; y < DUO_PEN; ++y)
        for (int x = 0; x < DUO_PEN; ++x) {
            float fx = (float)x + 0.5f - DUO_PEN / 2, fy = (float)y + 0.5f - DUO_PEN / 2, a = fabsf(fx), b = fabsf(fy);
            float in = hypotf(fx, fy), arm = a > b ? hypotf(a - q, fy) : hypotf(fx, b - q);
            float rim = fmaxf(cover(mid / 2 + 0.5f - in), cover((d + 7) / 2 + 0.5f - arm));
            uint32_t v = over(over(0xFF0B0B0Cu, GMK_CREAM, (int)(256 * cover(d / 2 + 0.5f - arm))), GMK_LIVE, (int)(256 * cover(dot / 2 + 0.5f - in)));
            out[y * DUO_PEN + x] = (v & 0xFFFFFFu) | (uint32_t)(rim * 255) << 24;
        }
    return out;
}
