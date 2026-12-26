/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/vscroll.h"
#include "core/dev_mode.h"
#include "core/hold.h"
#include "core/idle.h"
#include "core/motion.h"
#include "core/screen.h"
#include "core/stick.h"

#define STEP_PX    320
#define STEP_MS    240
#define SCREEN_PX  650
#define SCREEN_MS  280
#define GLIDE_MAX  (2 * SCREEN_H)   /* taps add up, this far at most */
#define HOLD_MS    140              /* held longer than a tap: the steady speed takes over */
#define HOLD_MIN   700.0            /* px/s ... */
#define HOLD_MAX   1800.0           /* ... after HOLD_RAMP */
#define HOLD_RAMP  1200.0
#define BTN_L2     6                /* pocket-inputd pad (main_input.c table) */
#define BTN_R2     7
#define TAIL_MS    120.0
#define STICK_PX   2400.0           /* px/s at full deflection */

void vs_stop(vscroll_t *v) { v->g_dist = v->g_done = v->vel = v->fy = v->fx = 0; v->dir = 0; }

void vs_blocked(vscroll_t *v) { v->g_dist = v->g_done = v->fy = 0; if (!v->dir) v->vel = 0; }

static void glide(vscroll_t *v, int px, Uint32 ms) {
    motion_poke();
    if (motion_level() > 0) { v->fy += px; return; }   /* reduced / off: there at once */
    double left = v->g_dist - v->g_done;
    if ((left > 0) != (px > 0)) left = 0;   /* the other way: what was left is dropped */
    left += px;
    if (left > GLIDE_MAX) left = GLIDE_MAX;
    if (left < -GLIDE_MAX) left = -GLIDE_MAX;
    v->g_dist = left;
    v->g_done = 0;
    v->g_dur = ms;
    v->g_t0 = SDL_GetTicks();
    v->vel = 0;
}

int vs_key(vscroll_t *v, input_action_t act, int *dir) {
    int step = act == ACT_R2 ? 1 : act == ACT_L2 ? -1 : 0;
    int page = act == ACT_CONFIRM || act == ACT_R1 || act == ACT_RIGHT ? 1 : act == ACT_L1 || act == ACT_LEFT ? -1 : 0;
    if (!step && !page) return 0;
    int again = act == v->key && v->rel == hold_releases() && v->press && !dev_snapshot_active();   /* key repeat */
    *dir = step + page;
    v->key = act;
    if (again && v->g_dist != v->g_done) return 1;
    Uint32 now = SDL_GetTicks();
    v->rel = hold_releases();
    v->press = now ? now : 1;
    v->dir = dev_snapshot_active() ? 0 : step;
    glide(v, *dir * (step ? STEP_PX : SCREEN_PX), step ? STEP_MS : SCREEN_MS);
    return again ? 1 : 2;
}

static int still_held(const vscroll_t *v) {
    int b = hold_pad_button(v->dir > 0 ? BTN_R2 : BTN_L2);
    return b >= 0 ? b : v->rel == hold_releases();
}

int vs_tick(vscroll_t *v, int sideways, int *dx, int *dy, int *stick) {
    Uint32 now = SDL_GetTicks();
    double dt = v->last ? (now - v->last) / 1000.0 : 1.0 / 60.0;
    if (dt > 0.05) dt = 0.05;   /* a stalled frame never jumps the page */
    float x, y;
    double want = 0;
    int busy = 0, steady = motion_level() > 0 ? 250 : HOLD_MS, on = stick_left(&x, &y);
    float ax = SDL_fabsf(x), ay = SDL_fabsf(y);
    if (!sideways || ax < 0.5f * ay) x = ax = 0;   /* mostly along one axis: stays on the column or line */
    else if (ay < 0.5f * ax) y = ay = 0;
    *stick = on && (ax > 0.02f || ay > 0.02f);
    if (*stick) {
        v->g_dist = v->g_done = v->vel = 0;
        v->dir = 0;   /* fy / fx stay: a gentle push is less than 1 px a frame */
        want = STICK_PX * y * ay * dt;
        v->fx += STICK_PX * x * ax * dt;
        busy = 1;
    } else {
        if (v->g_dist != v->g_done) {
            double t = (double)(now - v->g_t0) / v->g_dur, p = v->g_dist * motion_ease(t > 1 ? 1.0f : (float)t);
            want = p - v->g_done;
            v->g_done = t >= 1 ? v->g_dist : p;
            busy = 1;
        }
        if (v->dir && !still_held(v)) v->dir = 0;
        if (v->dir) {
            busy = 1;
            if (now - v->press >= (Uint32)steady) {
                double k = (now - v->press) / HOLD_RAMP;
                v->vel = v->dir * (HOLD_MIN + (HOLD_MAX - HOLD_MIN) * (k > 1 ? 1 : k));
                if (v->vel * v->dir * dt > want * v->dir) want = v->vel * dt;   /* never slower than this */
            }
        } else if (v->vel != 0) {   /* let go: a short stop */
            double cut = HOLD_MAX * dt * 1000.0 / TAIL_MS;
            if (motion_level() > 0 || (v->vel < 0 ? -v->vel : v->vel) <= cut) v->vel = 0;
            else { v->vel += v->vel > 0 ? -cut : cut; want += v->vel * dt; busy = 1; }
        }
    }
    v->last = busy ? now : 0;
    v->fy += want;
    *dy = (int)v->fy;
    *dx = (int)v->fx;
    v->fy -= *dy;
    v->fx -= *dx;
    if (busy) { motion_poke(); idle_poke(); }
    return busy;
}
