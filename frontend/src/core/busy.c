/* SPDX-License-Identifier: AGPL-3.0-only */
/* Moving dots while the UI thread is held up (busy.h). */
#include "core/busy.h"
#include "core/draw.h"

#include <math.h>
#include <string.h>

#define GAP 26
#define RAD 6
#define PILL 200.0f   /* how dark the pill is, of 255 */

static uint32_t *(*g_page)(int *pitch);
static struct {
    SDL_Thread *thr;
    SDL_mutex  *mx;
    SDL_cond   *cv;
    int         stop, pitch, kept;
    uint32_t   *at;         /* the top left of the dots on the page */
    Uint32      t0;
    SDL_Color   bg, ink;
} B;

void busy_set_page(uint32_t *(*page)(int *pitch)) { g_page = page; }

float busy_dot(int i, Uint32 ms) {
    float up = ms < 160 ? ms / 160.0f : 1.0f, s = sinf((ms / 900.0f - i * 0.16f) * 6.2831853f);
    return up * (0.3f + 0.7f * (s > 0 ? s : 0));
}

void busy_draw(SDL_Renderer *r, int cx, int cy, Uint32 ms, SDL_Color bg, SDL_Color ink) {
    bg.a = (Uint8)(PILL * (ms < 160 ? ms / 160.0f : 1.0f));
    draw_rrect(r, cx - BUSY_W / 2, cy - BUSY_H / 2, BUSY_W, BUSY_H, BUSY_H / 2, bg);
    for (int i = 0; i < 3; ++i) {
        SDL_Color c = ink;
        c.a = (Uint8)(ink.a * busy_dot(i, ms) + 0.5f);
        draw_disc(r, cx + (i - 1) * GAP, cy, RAD * 2, c);
    }
}

static uint32_t mix(uint32_t c, SDL_Color to, float k) {
    int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
    return 0xFF000000u | (uint32_t)(r + (to.r - r) * k + 0.5f) << 16 | (uint32_t)(g + (to.g - g) * k + 0.5f) << 8 | (uint32_t)(b + (to.b - b) * k + 0.5f);
}

static float in_disc(float dx, float dy, float rad) {
    float in = rad + 0.5f - sqrtf(dx * dx + dy * dy);
    return in <= 0 ? 0 : in >= 1 ? 1 : in;
}

static void paint(Uint32 ms) {
    static uint32_t under[BUSY_W * BUSY_H];   /* what the page showed there */
    uint32_t row[BUSY_W];
    float a[3], up = PILL / 255.0f * (ms < 160 ? ms / 160.0f : 1.0f), hh = BUSY_H / 2.0f;
    for (int y = 0; !B.kept && y < BUSY_H; ++y) memcpy(under + y * BUSY_W, B.at + (size_t)y * (size_t)B.pitch, sizeof(row));
    B.kept = 1;
    for (int i = 0; i < 3; ++i) a[i] = busy_dot(i, ms);
    for (int y = 0; y < BUSY_H; ++y) {
        float dy = y + 0.5f - hh;
        for (int x = 0; x < BUSY_W; ++x) {
            float px = x + 0.5f, end = px < hh ? hh : px > BUSY_W - hh ? BUSY_W - hh : px, k = 0;
            for (int i = 0; i < 3; ++i) k += a[i] * in_disc(px - (BUSY_W / 2.0f + (i - 1) * GAP), dy, RAD);
            row[x] = mix(mix(under[y * BUSY_W + x], B.bg, up * in_disc(px - end, dy, hh)), B.ink, k);
        }
        memcpy(B.at + (size_t)y * (size_t)B.pitch, row, sizeof(row));
    }
}

static int run(void *arg) {
    (void)arg;
    SDL_LockMutex(B.mx);
    while (!B.stop) {
        Sint32 ms = (Sint32)(SDL_GetTicks() - B.t0);
        if (ms >= 0) paint((Uint32)ms);
        SDL_CondWaitTimeout(B.cv, B.mx, ms >= 0 ? 33u : (Uint32)-ms);
    }
    SDL_UnlockMutex(B.mx);
    return 0;
}

void busy_begin(int cx, int cy, Uint32 t0, SDL_Color bg, SDL_Color ink) {
    busy_end();
    int pitch = 0;
    uint32_t *page = g_page ? g_page(&pitch) : NULL;
    if (!page) return;
    if (!B.mx) B.mx = SDL_CreateMutex();
    if (!B.cv) B.cv = SDL_CreateCond();
    if (!B.mx || !B.cv) return;
    B.at = page + (size_t)(cy - BUSY_H / 2) * (size_t)pitch + (cx - BUSY_W / 2);
    B.pitch = pitch; B.t0 = t0; B.bg = bg; B.ink = ink; B.stop = B.kept = 0;
    B.thr = SDL_CreateThreadWithStackSize(run, "busy-dots", 128 * 1024, NULL);
}

void busy_end(void) {
    if (!B.thr) return;
    SDL_LockMutex(B.mx);
    B.stop = 1;
    SDL_CondSignal(B.cv);
    SDL_UnlockMutex(B.mx);
    SDL_WaitThread(B.thr, NULL);
    B.thr = NULL;
}
