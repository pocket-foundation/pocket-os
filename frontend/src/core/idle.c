/* SPDX-License-Identifier: AGPL-3.0-only */
/* Screen-timeout state machine (docs/ux/screen-timeout.md). Pure logic: times
 * come from idle_tick() and the optional clock hook, so it is unit-testable. */
#include "core/idle.h"

#define FADE_DOWN_MS 600u   /* the 5 s pre-off dim: a gentle phone-like fade */
#define FADE_UP_MS   150u
#define SWALLOW_MS   250u
#define RELEASE_CAP_MS 3000u   /* a lost key-up never blocks input for longer */

static unsigned (*g_clock)(void);
static unsigned g_now, g_last_input, g_swallow_t0;
static int      g_timeout_s = 30;
static int      g_inhibit, g_relax;
static int      g_swallow, g_wait_release;
static int      g_forced;              /* off by request (display off): only input wakes it */
static idle_state_t g_state = IDLE_ON;
static int      g_fade_from = 100, g_fade_to = 100;
static unsigned g_fade_t0, g_fade_ms;
static int      g_level = 100;

static unsigned now_ms(void) { return g_clock ? g_clock() : g_now; }
static int elapsed(unsigned from, unsigned to) { return (int)(to - from); }

static void fade(int to, unsigned ms, unsigned now) {
    g_fade_from = g_level; g_fade_to = to; g_fade_t0 = now; g_fade_ms = ms;
}

static void step_fade(unsigned now) {
    if (g_level == g_fade_to) return;
    int t = elapsed(g_fade_t0, now);
    if (t < 0) t = 0;
    if (g_fade_ms == 0 || (unsigned)t >= g_fade_ms) { g_level = g_fade_to; return; }
    g_level = g_fade_from + (g_fade_to - g_fade_from) * t / (int)g_fade_ms;
}

static void wake(unsigned now) {
    g_state = IDLE_ON;
    g_forced = 0;
    fade(100, FADE_UP_MS, now);
}

void idle_set_clock(unsigned (*fn)(void)) { g_clock = fn; }

void idle_init(int timeout_s) {
    unsigned now = now_ms();
    g_timeout_s = timeout_s < 0 ? 0 : timeout_s;
    g_last_input = now;
    g_state = IDLE_ON; g_level = g_fade_from = g_fade_to = 100;
    g_swallow = g_wait_release = g_forced = 0;
}

void idle_force_off(void) {
    g_state = IDLE_OFF;
    g_level = g_fade_from = g_fade_to = 0;
    g_forced = 1;
    g_swallow = 0;   /* the press that asked for it is over; the next one wakes */
}

int idle_forced(void) { return g_forced && g_state == IDLE_OFF; }

void idle_set_timeout(int s) {
    g_timeout_s = s < 0 ? 0 : s;
    g_last_input = now_ms();
}

int idle_timeout(void) { return g_timeout_s; }

int idle_input(void) {
    unsigned now = now_ms();
    g_last_input = now;
    if (g_swallow) {
        int t = elapsed(g_swallow_t0, now);
        if (t < (int)SWALLOW_MS || (g_wait_release && t < (int)RELEASE_CAP_MS)) return 1;
        g_swallow = 0;
    }
    if (g_state != IDLE_ON || g_fade_to != 100) {   /* off, dim, or fading down */
        wake(now);
        g_swallow = 1; g_wait_release = 1; g_swallow_t0 = now;
        return 1;
    }
    return 0;
}

void idle_input_up(void) { g_wait_release = 0; }

void idle_poke(void) {
    unsigned now = now_ms();
    if (g_state == IDLE_OFF) return;   /* stays dark */
    g_last_input = now;
    if (g_state == IDLE_DIM) wake(now);
}

void idle_inhibit(int delta) {
    int was = g_inhibit;
    g_inhibit += delta;
    if (g_inhibit < 0) g_inhibit = 0;
    unsigned now = now_ms();
    if (was > 0 && g_inhibit == 0) g_last_input = now;   /* block released: clock restarts from zero */
    if (g_inhibit > 0 && g_state == IDLE_DIM) wake(now);
}

void idle_relax(int delta) { g_relax += delta; if (g_relax < 0) g_relax = 0; }

idle_state_t idle_tick(unsigned now) {
    g_now = now;
    step_fade(now);
    if (g_forced && g_state == IDLE_OFF) return g_state;   /* display off: stays dark whatever blocks dimming */
    if (g_timeout_s <= 0 || g_inhibit > 0) {
        if (g_state == IDLE_DIM) wake(now);
        if (g_timeout_s <= 0 && g_state == IDLE_OFF) wake(now);   /* switched to never */
        if (g_inhibit > 0) g_last_input = now;
        step_fade(now);
        return g_state;
    }
    int t = (int)(g_timeout_s * 1000u);
    if (g_relax > 0 && t < (int)IDLE_LONG_MS) t = (int)IDLE_LONG_MS;
    int idle = elapsed(g_last_input, now);
    if (g_state == IDLE_ON && idle >= t - (int)IDLE_DIM_LEAD_MS) {
        g_state = IDLE_DIM;
        fade(IDLE_DIM_PCT, FADE_DOWN_MS, now);
    }
    if (g_state == IDLE_DIM && idle >= t) {
        g_state = IDLE_OFF;
        g_level = g_fade_from = g_fade_to = 0;
    }
    step_fade(now);
    return g_state;
}

idle_state_t idle_state(void) { return g_state; }
int  idle_level(void) { return g_level; }
int  idle_animating(void) { return g_level != g_fade_to; }

void idle_resume(void) {
    unsigned now = now_ms();
    g_state = IDLE_ON;
    g_level = g_fade_from = g_fade_to = 100;
    g_last_input = now;
    g_swallow = g_wait_release = g_forced = 0;
}
