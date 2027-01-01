/* SPDX-License-Identifier: AGPL-3.0-only */
/* Panel vblank clock (core/vblank.h). The fbpan thread notes each landing;
 * the UI thread reads under a spin lock (a handful of words, no waits). */
#define _POSIX_C_SOURCE 200809L
#include "core/vblank.h"

#include <math.h>
#include <time.h>

#define PRIOR_US    (1e6 / 60.0)   /* until measured (only the grid that sorts the first landings) */
#define MIN_SAMPLES 240            /* ~4 s of landings before the rate is trusted */
#define MAX_SLEEP   40000          /* never sleep longer than this for a predicted vblank */
#define AHEAD       4              /* turns a paced game may be ahead of the panel (pictures that wait) */

static SDL_SpinLock g_lk;
static Uint64 g_last_t, g_last_n, g_notes;   /* last landing: time, vblank index; landings so far */
static double g_sum_dt, g_sum_n, g_period = PRIOR_US;
static int    g_samples;
/* UI thread only */
static Uint64 g_seen, g_cur;   /* landings at the last frame start; the current frame's vblank */
static int    g_pace;
static Uint64 g_off;           /* how far g_cur was ahead of the panel's count when pacing began */
static SDL_atomic_t g_beat;

Uint64 vblank_now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (Uint64)ts.tv_sec * 1000000u + (Uint64)ts.tv_nsec / 1000u;
}

void vblank_note(void) {
    Uint64 t = vblank_now_us();
    SDL_AtomicLock(&g_lk);
    if (g_notes) {
        double dt = (double)(t - g_last_t), p = g_period, k = floor(dt / p + 0.5);
        /* 1..4 periods apart, unambiguously: a sample of the period. Wake-up
         * jitter cancels out (the sum of the gaps is last - first landing);
         * a long idle gap only moves the index. */
        if (k >= 1 && k <= 4 && fabs(dt - k * p) < 0.4 * p) {
            g_sum_dt += dt; g_sum_n += k;
            if (++g_samples >= 8) g_period = g_sum_dt / g_sum_n;
            if (g_sum_n > 4096) { g_sum_dt *= 0.5; g_sum_n *= 0.5; }   /* follow slow drift */
        }
        g_last_n += k < 1 ? 1 : (Uint64)k;
    }
    g_last_t = t;
    ++g_notes;
    SDL_AtomicUnlock(&g_lk);
}

double vblank_hz(void) {
    SDL_AtomicLock(&g_lk);
    double hz = g_samples >= MIN_SAMPLES ? 1e6 / g_period : 0.0;
    SDL_AtomicUnlock(&g_lk);
    return hz;
}

static void sleep_us(Uint64 us) {
    struct timespec ts = {(time_t)(us / 1000000u), (long)(us % 1000000u) * 1000L};
    while (nanosleep(&ts, &ts) != 0) {}
}

static void sleep_to(Uint64 t, Uint64 now) { if (t > now && t - now < MAX_SLEEP) sleep_us(t - now); }

void vblank_frame_begin(int queued) {
    SDL_AtomicLock(&g_lk);
    Uint64 notes = g_notes, lt = g_last_t, ln = g_last_n;
    double p = g_period;
    SDL_AtomicUnlock(&g_lk);
    if (!notes) { ++g_cur; return; }   /* no clock (desktop): count frames */
    Uint64 now = vblank_now_us();
    Uint64 idx = ln + (now > lt ? (Uint64)((double)(now - lt) / p) : 0);
    int beat = SDL_AtomicGet(&g_beat);
    if (g_pace && beat) {
        g_seen = notes;
        if (idx <= g_cur) sleep_to(lt + (Uint64)((double)(g_cur + 1 - ln) * p), now);
        g_cur = idx > g_cur ? idx : g_cur + 1;
        return;
    }
    if (notes != g_seen || queued) {   /* a pan landed since the last frame began: a real vblank. Or it will. */
        g_seen = notes;
        /* A turn without a picture finds the landing of an older one: that is no vblank of its own. Without
         * this the game ran up to 4 % too fast, and its sound piled up until some was thrown away (pops). */
        Uint64 turn = g_cur + 1 - (g_pace ? g_off : 0);
        if (g_pace && turn > idx + AHEAD) sleep_to(lt + (Uint64)((double)(turn - AHEAD - ln) * p), now);
        g_cur = idx > g_cur + 1 ? idx : g_cur + 1;
        if (!g_pace) g_off = g_cur > idx ? g_cur - idx : 0;
        return;
    }
    if (g_pace && idx <= g_cur) {   /* nothing was shown: wait for the next vblank by the clock */
        sleep_to(lt + (Uint64)((double)(idx + 1 - ln) * p), now);
        ++g_cur;   /* one vblank on for the game, whatever the index says */
        return;
    }
    if (idx > g_cur) g_cur = idx;
}

Uint64 vblank_index(void) { return g_cur; }
void   vblank_pace(int on) { g_pace = on ? 1 : 0; if (!on) vblank_beat(0); }
void   vblank_beat(int vblanks) { SDL_AtomicSet(&g_beat, vblanks); }
int    vblank_beaten(void) { return SDL_AtomicGet(&g_beat) > 1; }
void   vblank_hold(void) {
    int beat = SDL_AtomicGet(&g_beat);
    if (beat < 2) return;
    SDL_AtomicLock(&g_lk);
    Uint64 lt = g_last_t; double p = g_period;
    SDL_AtomicUnlock(&g_lk);
    sleep_to(lt + (Uint64)((beat - 0.6) * p), vblank_now_us());   /* the pan then lands at the vblank after */
}
