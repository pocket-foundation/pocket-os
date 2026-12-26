/* SPDX-License-Identifier: AGPL-3.0-only */
#include "anim.h"

#include <math.h>

typedef struct { double ax, bx, cx, ay, by, cy; } bez_t;

static bez_t bez(double x1, double y1, double x2, double y2) {
    bez_t b;
    b.cx = 3 * x1; b.bx = 3 * (x2 - x1) - b.cx; b.ax = 1 - b.cx - b.bx;
    b.cy = 3 * y1; b.by = 3 * (y2 - y1) - b.cy; b.ay = 1 - b.cy - b.by;
    return b;
}

/* cubic-bezier(x1, y1, x2, y2) at x: 8 Newton steps on x (same as the mock). */
static double ease(const bez_t *b, double x) {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    double t = x;
    for (int i = 0; i < 8; ++i) {
        double f = ((b->ax * t + b->bx) * t + b->cx) * t - x;
        double d = (3 * b->ax * t + 2 * b->bx) * t + b->cx;
        if (fabs(f) < 1e-5 || d == 0) break;
        t -= f / d;
    }
    return ((b->ay * t + b->by) * t + b->cy) * t;
}

static bez_t E_STD, E_OUT;
static int g_init;

static void init_curves(void) {
    E_STD = bez(0.4, 0, 0.2, 1);
    E_OUT = bez(0, 0, 0.2, 1);
    g_init = 1;
}

/* Unit step response of a mass-1 spring (stiffness k, damping c), zero start velocity. */
static double spring(double ms, double k, double c) {
    if (ms <= 0) return 0;
    double t = ms / 1000.0, w0 = sqrt(k), z = c / (2 * w0), wd = w0 * sqrt(1 - z * z);
    return 1 - exp(-z * w0 * t) * (cos(wd * t) + (z * w0 / wd) * sin(wd * t));
}

static double seg(double t, double a, double b) { return t <= a ? 0 : t >= b ? 1 : (t - a) / (b - a); }

/* Time since the latest trigger of a periodic event; triggers at/after `limit` never fire. */
static double since(double lt, double offset, double period, double limit) {
    double u = fmin(lt, limit - 1e-6) - offset;
    if (u < 0) return -1;
    return lt - (offset + floor(u / period) * period);
}

uint32_t mix_rgb(uint32_t a, uint32_t b, double p) {
    if (p <= 0) return a;
    if (p >= 1) return b;
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8) {
        double va = (a >> sh) & 0xFF, vb = (b >> sh) & 0xFF;
        out |= (uint32_t)lround(va + (vb - va) * p) << sh;
    }
    return out;
}

double boot_exit_start(double vt) {
    double t = vt > T_LOOP ? vt : T_LOOP;
    return T_LOOP + ceil((t - T_LOOP) / STEP_MS - 1e-9) * STEP_MS;
}

void boot_state(double vt, double xs, boot_state_t *s) {
    if (!g_init) init_curves();
    double off = ease(&E_STD, seg(vt, 200, 520));   /* lamp test: accents go dark */
    s->sub = (float)(1 - off);
    s->wm = 1;
    s->done = 0;

    /* The badge stays fully lit and "OS" stays coral: the old key-tile "lamp test"
     * (dim the mark, OS to grey, relight) only muddied the full-colour badge. */
    double mk = 1;
    s->os = C_BRAND_OS;

    /* step row arrives */
    for (int i = 0; i < 4; ++i) {
        double t0 = 2320 + 70 * i;
        s->step_c[i] = mix_rgb(C_BG, C_TRACK, ease(&E_STD, seg(vt, t0, t0 + 200)));
        s->step_s[i] = (float)(vt < t0 ? 0 : 0.4 + 0.6 * spring(vt - t0, 500, 26));
    }

    /* loop: a 4-step bar of ink steps */
    double lt = vt - T_LOOP, lim = xs < 0 ? INFINITY : xs - T_LOOP;
    if (lt >= 0) {
        for (int i = 0; i < 4; ++i) {
            double tau = since(lt, i * STEP_MS, 4 * STEP_MS, lim);
            double lv = tau < 0 ? 0 : tau < 60 ? tau / 60 : 1 - ease(&E_OUT, seg(tau, 60, 620));
            s->step_c[i] = mix_rgb(C_TRACK, C_TEXT, lv);
        }
    }

    /* exit part 1 (this program): ready chord, then steps and wordmark leave */
    if (xs >= 0 && vt >= xs) {
        double e = vt - xs, chord = seg(e, 0, 70), out = ease(&E_STD, seg(e, 140, 340));
        for (int i = 0; i < 4; ++i) {
            uint32_t on = mix_rgb(s->step_c[i], C_TEXT, chord);
            s->step_c[i] = mix_rgb(on, C_BG, out);
            s->step_s[i] = (float)(1 - 0.4 * out);
        }
        s->wm = (float)(1 - ease(&E_STD, seg(e, 60, 320)));
        if (e >= X1_MS) s->done = 1;
    }
    s->mark = (float)mk;
}
