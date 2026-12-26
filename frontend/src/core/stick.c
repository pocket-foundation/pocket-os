/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/stick.h"

#include <SDL.h>
#include <math.h>

#define DEAD 0.20f        /* ~20 % of the travel: Hall sticks rest a little off centre */
#define WANT_MS 250u      /* a reader within this window keeps frames coming */

static int    g_ax[2];
static Uint32 g_read_at;
static int    g_read;

void stick_set_left(int axis, int value) {
    if (axis < 0 || axis > 1) return;
    g_ax[axis] = value < -32767 ? -32767 : value > 32767 ? 32767 : value;
}

static int deflected(float *x, float *y) {
    float fx = g_ax[0] / 32767.0f, fy = g_ax[1] / 32767.0f;
    float m = sqrtf(fx * fx + fy * fy);
    if (m <= DEAD) { *x = *y = 0.0f; return 0; }
    float k = (m > 1.0f ? 1.0f : m);   /* radial dead zone, rescaled so the edge of it is 0 */
    k = (k - DEAD) / (1.0f - DEAD) / m;
    *x = fx * k;
    *y = fy * k;
    return 1;
}

int stick_left(float *x, float *y) {
    g_read = 1;
    g_read_at = SDL_GetTicks();
    return deflected(x, y);
}

int stick_busy(void) {
    float x, y;
    if (!g_read || SDL_GetTicks() - g_read_at > WANT_MS) return 0;
    return deflected(&x, &y);
}
