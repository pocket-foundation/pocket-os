/* SPDX-License-Identifier: AGPL-3.0-only */
/* CPU clock floor while a game plays, by feedback from the frame time (games_clock.h). */
#include "domains/games/games_clock.h"
#include "core/sys_hw.h"

#include <SDL.h>

#define START_KHZ 1200000
#define HIGH      0.80    /* busier than this: a step up */
#define LOW       0.50    /* every turn below this ... */
#define CALM_MS   4000    /* ... for this long: a step down */
#define UP_GAP_MS 250     /* the last step up needs a moment to show */

#define TOP_KHZ   100000000   /* the highest there is */

#define PLAY_NICE (-10)   /* ahead of kswapd, web and usb; the sound thread is at -20 */

static int    g_nice;     /* the playing thread is ahead of the others */
static int    g_khz;      /* 0 = no floor */
static int    g_keep;     /* where this game was before a pause */
static int    g_late;     /* late turns since the last step */
static Uint32 g_up_at, g_calm_at;

static void set(int khz) { g_khz = sys_hw_cpu_floor(khz); }

void games_clock_play(int heavy) {
    if (!g_nice) { g_nice = 1; sys_hw_nice(PLAY_NICE); }
    if (g_khz) return;
    set(heavy ? TOP_KHZ : g_keep > START_KHZ ? g_keep : START_KHZ);
    g_late = 0;
    g_up_at = g_calm_at = SDL_GetTicks();
    if (!g_khz) g_khz = -1;
}

void games_clock_turn(double busy, int late) {
    Uint32 now = SDL_GetTicks();
    if (g_khz <= 0) return;   /* no cpufreq here */
    if (late || busy > HIGH) {
        g_late += late;
        /* Late again and again: all of it now, a fight does not wait for one step after the other. */
        if (now - g_up_at >= UP_GAP_MS) { set(g_late >= 3 ? TOP_KHZ : g_khz + 1); g_up_at = now; g_late = 0; }
        g_calm_at = now;
    } else if (busy > LOW) g_calm_at = now;
    else if (now - g_calm_at >= CALM_MS) { set(g_khz - 1); g_calm_at = now; }
}

void games_clock_release(int pause) {
    if (g_khz > 0) { sys_hw_cpu_floor(0); g_keep = g_khz; }
    if (!pause) g_keep = 0;
    g_khz = 0;
    if (g_nice) { g_nice = 0; sys_hw_nice(0); }
}
