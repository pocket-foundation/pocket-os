/* SPDX-License-Identifier: AGPL-3.0-only */
/* The small plates over a running game in the new look: painted once into plain memory when what they say changes, then
 * only copied, whole and opaque (/dev/fb0 honours alpha), or shown as a texture where the page is drawn by SDL. */
#include "domains/games/games_mark_dots.h"
#include "domains/games/games_icons.h"
#include "core/types.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RAD 16

void gmk_begin(gmark_t *m, int w, SDL_Color fill) {
    if (w > SCREEN_W - 2 * GMK_X) w = SCREEN_W - 2 * GMK_X;
    if (!m->px && !(m->px = malloc((size_t)(SCREEN_W - 2 * GMK_X) * GMK_H * 4))) return;
    uint32_t v = 0xFF000000u | (uint32_t)fill.r << 16 | (uint32_t)fill.g << 8 | fill.b;
    m->w = w;
    m->fresh = 1;
    for (int i = 0; i < w * GMK_H; ++i) m->px[i] = v;
}

static uint32_t over(uint32_t a, SDL_Color c, int k) {   /* k of 256 */
    uint32_t o = 0xFF000000u;
    const int s[3] = {c.r, c.g, c.b};
    for (int i = 0; i < 3; ++i) { int sh = 16 - 8 * i, b = (int)(a >> sh & 255); o |= (uint32_t)(b + (s[i] - b) * k / 256) << sh; }
    return o;
}

static void disc(gmark_t *m, float cx, float cy, float d, SDL_Color c) {
    for (int y = (int)(cy - d / 2 - 1); y <= (int)(cy + d / 2 + 1); ++y)
        for (int x = (int)(cx - d / 2 - 1); x <= (int)(cx + d / 2 + 1); ++x) {
            if (x < 0 || y < 0 || x >= m->w || y >= GMK_H) continue;
            float k = d / 2 + 0.5f - hypotf((float)x + 0.5f - cx, (float)y + 0.5f - cy);
            if (k > 0) m->px[y * m->w + x] = over(m->px[y * m->w + x], c, k >= 1 ? 256 : (int)(k * 256));
        }
}

int gmk_rows(gmark_t *m, const unsigned char *g, int cols, int rows, int x, SDL_Color c) {
    int y = (GMK_H - rows * GMK_P) / 2;
    for (int i = 0; m && m->px && i < cols * rows; ++i)
        if (g[i / cols] >> (cols - 1 - i % cols) & 1) disc(m, (float)(x + i % cols * GMK_P) + GMK_P / 2.0f, (float)(y + i / cols * GMK_P) + GMK_P / 2.0f, GMK_P * 1.0f, c);
    return x + cols * GMK_P;
}

int gmk_word(gmark_t *m, const char *s, int x, SDL_Color c) {
    static const unsigned char dot[7] = {0, 0, 0, 0, 0, 0, 1}, by[7] = {0, 0, 0x11, 0x0A, 0x04, 0x0A, 0x11};
    for (; *s; ++s) {
        const unsigned char *g = *s == '.' ? dot : *s == '*' ? by : *s == ' ' ? NULL : games_icon_glyph(*s);
        x = (g ? gmk_rows(m, g, *s == '.' ? 1 : 5, 7, x, c) : x + 2 * GMK_P) + GMK_P;
    }
    return x;   /* one dot of air behind the last letter */
}

/* The corner's first covered pixel in row y. */
static int inset(int y) {
    int d = y < RAD ? RAD - y : y >= GMK_H - RAD ? y - (GMK_H - RAD) + 1 : 0;
    return d ? RAD - (int)(sqrtf((float)(RAD * RAD) - ((float)d - 0.5f) * ((float)d - 0.5f)) + 0.5f) : 0;
}

void gmk_copy(const gmark_t *m, void *mem, int stride, int x) {
    if (!m->px || !m->w) return;
    for (int y = 0; y < GMK_H; ++y) {
        int in = inset(y);
        uint32_t *row = (uint32_t *)(void *)((unsigned char *)mem + (size_t)(GMK_Y + y) * (size_t)stride);
        memcpy(row + x + in, m->px + y * m->w + in, (size_t)(m->w - 2 * in) * 4);
    }
}

void gmk_show(gmark_t *m, SDL_Renderer *r, int x) {
    if (!m->px || !m->w) return;
    int w = 0;
    if (m->t && m->r == r) SDL_QueryTexture(m->t, NULL, NULL, &w, NULL);
    if (!m->t || m->r != r || w != m->w) {
        if (m->t && m->r == r) SDL_DestroyTexture(m->t);
        m->t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, m->w, GMK_H);
        m->r = r;
        m->fresh = 1;
        if (!m->t) return;
        SDL_SetTextureBlendMode(m->t, SDL_BLENDMODE_BLEND);
    }
    void *p;
    int pitch;
    if (m->fresh && SDL_LockTexture(m->t, NULL, &p, &pitch) == 0) {
        for (int y = 0; y < GMK_H; ++y) {
            uint32_t *row = (uint32_t *)(void *)((unsigned char *)p + (size_t)y * (size_t)pitch);
            memcpy(row, m->px + y * m->w, (size_t)m->w * 4);
            for (int i = 0; i < RAD && (y < RAD || y >= GMK_H - RAD); ++i) {
                float dy = y < RAD ? (float)(RAD - y) - 0.5f : (float)(y - GMK_H + RAD) + 0.5f, k = RAD + 0.5f - hypotf((float)(RAD - i) - 0.5f, dy);
                uint32_t a = k <= 0 ? 0 : k >= 1 ? 255 : (uint32_t)(k * 255);
                row[i] = (row[i] & 0xFFFFFFu) | a << 24;
                row[m->w - 1 - i] = (row[m->w - 1 - i] & 0xFFFFFFu) | a << 24;
            }
        }
        SDL_UnlockTexture(m->t);
        m->fresh = 0;
    }
    SDL_RenderCopy(r, m->t, NULL, &(SDL_Rect){x, GMK_Y, m->w, GMK_H});
}
