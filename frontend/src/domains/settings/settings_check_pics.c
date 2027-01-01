/* SPDX-License-Identifier: AGPL-3.0-only */
/* "Check the controls": the ready-made pictures of buttons, cross and sticks (assets/controls, scripts/gen-controls.py) and
 * what is put together from them (settings_check.h). Both looks use them. */
#include "domains/settings/settings_check.h"
#include "core/draw.h"
#include "core/pic_file.h"
#include "core/ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI2 6.2831853f
#define CAP 208          /* one tilt of the stick, 16 to a picture */
#define CAPS 7
#define GRID 5           /* tilts either side of upright */
#define RING_W 292
static const SDL_Color TICK = {0x5b, 0x5c, 0x66, 255}, HALF = {0x8d, 0x8a, 0x86, 255};

static const char *const FILES[P_N] = {"deck", "capsh", "ring", "pillglow", "home-dark", "home-light", "knob-dark", "knob-light", "side-dark", "side-light",
    "pill-dark-up", "pill-light-up", "pill-dark-dn", "pill-light-dn", "small-dark-up", "small-light-up", "small-dark-dn", "small-light-dn",
    "sh1-dark-up", "sh1-light-up", "sh1-dark-dn", "sh1-light-dn", "sh2-dark-up", "sh2-light-up", "sh2-dark-dn", "sh2-light-dn",
    "round-dark-up", "round-light-up", "round-dark-dn", "round-light-dn", "round-coral-up", "round-coral-dn", "round-green-up", "round-green-dn"};
static SDL_Texture *g_t[P_N], *g_cap[CAPS], *g_ticks[2], *g_pad;
static signed char g_cap_seen[CAPS];
static unsigned char *g_arm[2][9];     /* the cross, dark and light, in its nine tilts */
static int g_loaded, g_pad_key = -1;
static uint64_t g_ticks_key[2];

static SDL_Texture *upload(SDL_Renderer *r, const void *px, int w, int h, int blend) {
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!t) return NULL;
    SDL_UpdateTexture(t, NULL, px, w * 4);
    SDL_SetTextureBlendMode(t, blend ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
    return t;
}

static SDL_Texture *picture(SDL_Renderer *r, const char *name, const SDL_Color *on) {   /* on: lay it on this colour, solid pictures copy faster */
    int w = 0, h = 0;
    unsigned char *px = pic_pixels("controls", name, &w, &h);
    if (!px) return NULL;
    if (on) for (unsigned char *p = px, *e = px + (size_t)w * (size_t)h * 4; p < e; p += 4) {
        p[0] = (unsigned char)((p[0] * p[3] + on->r * (255 - p[3])) / 255);
        p[1] = (unsigned char)((p[1] * p[3] + on->g * (255 - p[3])) / 255);
        p[2] = (unsigned char)((p[2] * p[3] + on->b * (255 - p[3])) / 255);
        p[3] = 255;
    }
    SDL_Texture *t = upload(r, px, w, h, on == NULL);
    free(px);
    return t;
}

static void load_cap(SDL_Renderer *r, int k) {
    char n[8];
    if (g_cap_seen[k]) return;
    g_cap_seen[k] = 1;
    snprintf(n, sizeof(n), "cap%d", k);
    g_cap[k] = picture(r, n, NULL);
}

void ck_load(app_ctx_t *ctx, SDL_Renderer *r) {
    if (g_loaded) return;
    g_loaded = 1;
    SDL_Color bg = CK_BG(ctx);
    for (int i = ui_dots() ? P_DECK + 1 : 0; i < P_N; ++i) g_t[i] = picture(r, FILES[i], i == P_DECK ? &bg : NULL);
    for (int k = 0; k < 2; ++k) for (int i = 0; i < 9; ++i) {
        char n[24];
        int w = 0, h = 0;
        snprintf(n, sizeof(n), "dpad-%s-%d%d", k ? "light" : "dark", i % 3 - 1, i / 3 - 1);
        g_arm[k][i] = pic_pixels("controls", n, &w, &h);
        if (g_arm[k][i] && (w != 236 || h != 240)) { free(g_arm[k][i]); g_arm[k][i] = NULL; }
    }
    load_cap(r, 3);   /* upright: shown at once; the others follow one a round */
}

int ck_draw_load_some(SDL_Renderer *r) {
    for (int k = 0; g_loaded && k < CAPS; ++k) if (!g_cap_seen[k]) { load_cap(r, k); return 1; }
    return 0;
}

static void drop(SDL_Texture **t) { if (*t) SDL_DestroyTexture(*t); *t = NULL; }

void ck_draw_free(void) {
    for (int i = 0; i < P_N; ++i) drop(&g_t[i]);
    for (int i = 0; i < CAPS; ++i) { drop(&g_cap[i]); g_cap_seen[i] = 0; }
    for (int k = 0; k < 2; ++k) { drop(&g_ticks[k]); g_ticks_key[k] = 0; for (int i = 0; i < 9; ++i) { free(g_arm[k][i]); g_arm[k][i] = NULL; } }
    drop(&g_pad);
    g_loaded = 0;
    g_pad_key = -1;
}

void ck_put(SDL_Renderer *r, int p, int x, int y, int ox, int oy) {
    int w = 0, h = 0;
    if (!g_t[p]) return;
    SDL_QueryTexture(g_t[p], NULL, NULL, &w, &h);
    SDL_RenderCopy(r, g_t[p], NULL, &(SDL_Rect){x - ox, y - oy, w, h});
}

SDL_Texture *ck_pic(int p) { return g_t[p]; }

static float seg(float x, float y, float ca, float sa, float r0, float r1) {   /* how far from a stroke that points outwards */
    float along = x * ca + y * sa, off = fabsf(y * ca - x * sa);
    float a = along < r0 ? r0 - along : along > r1 ? along - r1 : 0;
    return hypotf(a, off);
}

/* Reach: a stroke for each direction, as long as the stick went that way. */
static void ticks_make(SDL_Renderer *r, const ck_stick_t *s, int k) {
    unsigned char len[CK_BINS], col[CK_BINS];
    float off = s->v == CK_OFF ? atan2f(s->ry, s->rx) : 0;
    uint64_t key = 1469598103934665603u;
    for (int i = 0; i < CK_BINS; ++i) {
        float v = s->bin[i], l = v > 0.5f ? 6 + 12 * (v - 0.5f) / 0.5f : 5;
        col[i] = v >= CK_FULL ? 2 : v > 0.5f ? 1 : 0;
        if (s->gap >> i & 1) { col[i] = 3; l = v > 0.5f ? fmaxf(5, l * 0.6f) : 5; }
        if (s->v == CK_OFF && fabsf(remainderf((float)i / CK_BINS * PI2 - off, PI2)) < 0.3f) { col[i] = 3; l = 18; }
        len[i] = (unsigned char)lroundf(l);
        key = (key ^ (uint64_t)(len[i] * 4 + col[i])) * 1099511628211u;
    }
    if (g_ticks[k] && key == g_ticks_key[k]) return;
    static uint32_t px[RING_W * RING_W];
    const SDL_Color C[4] = {TICK, HALF, CK_CREAM, CK_YELLOW};
    memset(px, 0, sizeof(px));
    for (int i = 0; i < CK_BINS; ++i) {
        float a = (float)i / CK_BINS * PI2, ca = cosf(a), sa = sinf(a), r1 = 121.0f + (float)len[i] - 3;
        int cx = (int)(RING_W / 2 + ca * 129), cy = (int)(RING_W / 2 + sa * 129);
        for (int y = cy - 13; y <= cy + 13; ++y) for (int x = cx - 13; x <= cx + 13; ++x) {
            if (x < 0 || y < 0 || x >= RING_W || y >= RING_W) continue;
            float in = 3.0f - seg((float)x + 0.5f - RING_W / 2, (float)y + 0.5f - RING_W / 2, ca, sa, 121, r1);
            if (in <= 0) continue;
            SDL_Color c = C[col[i]];
            px[y * RING_W + x] = (uint32_t)((in >= 1 ? 1.0f : in) * 255) << 24 | (uint32_t)c.b << 16 | (uint32_t)c.g << 8 | c.r;
        }
    }
    if (!g_ticks[k]) g_ticks[k] = upload(r, px, RING_W, RING_W, 1);
    else SDL_UpdateTexture(g_ticks[k], NULL, px, RING_W * 4);
    g_ticks_key[k] = key;
}

void ck_ticks(SDL_Renderer *r, const ck_stick_t *s, int k, int cx, int cy) {
    ticks_make(r, s, k);
    if (g_ticks[k]) SDL_RenderCopy(r, g_ticks[k], NULL, &(SDL_Rect){cx - RING_W / 2, cy - RING_W / 2, RING_W, RING_W});
}

static void lean(float x, float y, float *ox, float *oy) {   /* where the top of the stick is, pushed that far */
    float m = hypotf(x, y), a = m * 21.5f / 360 * PI2, s = m > 0 ? sinf(a) / m : 0;
    *ox = 82 * s * x;
    *oy = 82 * s * y - 0.42f * 82 * (cosf(a) - 1);
}

void ck_cap(SDL_Renderer *r, const ck_stick_t *s, int cx, int cy, int dn) {
    if (g_t[P_CAPSH]) SDL_SetTextureAlphaMod(g_t[P_CAPSH], ui_dots() && ui_light() ? 90 : 255);   /* on a light page a shadow is soft */
    int n = 0, best = 0;
    float bd = 99, bx = 0, by = 0;
    for (int j = -GRID; j <= GRID; ++j) for (int i = -GRID; i <= GRID; ++i) {
        float g = hypotf((float)i, (float)j);
        if (g > GRID + 0.75f) continue;
        float q = g > GRID ? GRID / g : 1, x = (float)i / GRID * q, y = (float)j / GRID * q, d = hypotf(x - s->x, y - s->y);
        if (d < bd) { bd = d; best = n; bx = x; by = y; }
        ++n;
    }
    float px, py, qx, qy;
    lean(s->x, s->y, &px, &py);
    lean(bx, by, &qx, &qy);
    ck_put(r, P_CAPSH, cx + (int)lroundf(px * 1.05f - (float)dn * 1.4f), cy + (int)lroundf(py * 1.05f + 7 - (float)dn * 1.6f), 140, 140);
    load_cap(r, best / 16);
    SDL_Rect from = {best % 4 * CAP, best % 16 / 4 * CAP, CAP, CAP};
    if (g_cap[best / 16]) SDL_RenderCopy(r, g_cap[best / 16], &from,
        &(SDL_Rect){cx + (int)lroundf(px - qx) - CAP / 2, cy + 7 + dn + (int)lroundf(py - qy) - CAP / 2, CAP, CAP});
}

void ck_cross(SDL_Renderer *r, const ck_state_t *c, int cx, int cy, int flip) {
    static const int ID[4] = {CK_UP, CK_DOWN, CK_LEFT, CK_RIGHT};
    int tilt = (c->b[CK_RIGHT].down - c->b[CK_LEFT].down + 1) + 3 * (c->b[CK_DOWN].down - c->b[CK_UP].down + 1), key = tilt;
    for (int i = 0; i < 4; ++i) key |= ((c->b[ID[i]].n > 0) != flip) << (4 + i);
    const uint32_t *dark = (const uint32_t *)(const void *)g_arm[0][tilt], *light = (const uint32_t *)(const void *)g_arm[1][tilt];
    if (dark && light && (key != g_pad_key || !g_pad)) {   /* the arms that work are light, the seams run through the middle */
        static uint32_t px[236 * 240];
        for (int y = 0; y < 240; ++y) for (int x = 0; x < 236; ++x) {
            int dx = x - 118, dy = y - 109, arm = abs(dy) >= abs(dx) ? (dy < 0 ? 0 : 1) : dx < 0 ? 2 : 3;
            uint32_t v = (key >> (4 + arm) & 1 ? light : dark)[y * 236 + x];
            if (flip && key >> (4 + arm) & 1)   /* on a light page what waits is grey: cream would look lit */
                v = (v & 0xFF000000u) | ((v >> 16 & 255) * CK_WAIT / 255) << 16 | ((v >> 8 & 255) * CK_WAIT / 255) << 8 | (v & 255) * CK_WAIT / 255;
            px[y * 236 + x] = v;
        }
        if (!g_pad) g_pad = upload(r, px, 236, 240, 1);
        else SDL_UpdateTexture(g_pad, NULL, px, 236 * 4);
        g_pad_key = key;
    }
    if (g_pad) SDL_RenderCopy(r, g_pad, NULL, &(SDL_Rect){cx - 118, cy - 116, 236, 240});
}
