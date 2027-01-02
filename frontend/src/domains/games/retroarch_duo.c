/* SPDX-License-Identifier: AGPL-3.0-only */
/* Two screens on one panel: the slide and the pen (retroarch_duo.h). */
#include "domains/games/retroarch_duo.h"
#include "domains/games/retroarch_abi.h"

#include <math.h>
#include <string.h>

#define SWING     34.0    /* 1/s: a spring without overshoot, 90 % of the way after 0.12 s, at rest after 0.27 s */
#define HOLD      0.3     /* s: L2 held this long was a short look */
#define MID_X     128.0f
#define MID_Y     96.0f
#define EDGE_X    123.0f  /* the outermost 5 pixels are not reached: the pen stays in sight */
#define EDGE_Y    91.0f
#define RIM       0.94f   /* of the stick's way: the screen's edge */
#define REST      0.04f
#define BACK      16.0f   /* DS pixels a poll: the stick was let go while the pen touches, it is drawn back to the middle in 0.13 s */
#define STICKS    6.0f    /* DS pixels: a touch that moves less is a tap, not a line ... */
#define FREE      30.0f   /* ... and has caught up with the stick by here */
#define LATE      7       /* polls at rest (0.12 s): a touch this late still lands where the stick aimed, though the pen is back already */
#define TAP       12      /* polls: a touch this short is a tap, letting go of the stick meanwhile does not drag it */
#define TOUCH_MIN 3       /* polls: games that look 20 times a second see a tap too */
#define NUDGE     90      /* polls: how long the strip says where the pen is */
#define TIMES     3
/* The other way, a pointer: the stick pushes the pen, and it stays. */
#define DEAD      0.10f
#define SPEED     3.6f    /* DS pixels a poll at the rim: across the screen in 1.2 s */
#define SEEN      120     /* polls after the last move until it is hidden (2 s); the next touch is still there */

static struct {
    int    on, stopped, pointer, f2;
    double cam, vel, held;
    int    tgt, home, l2, r2;
    int    nudge, sw, pn;
    struct {
        float x, y, r, qx, qy, ax, ay;
        int down, want, rel, cnt;     /* touching; asked for; let go; polls it still has to last */
        int late, calm;               /* the stick was let go just now ... */
        float mx, my, ox, oy;         /* ... and aimed here; where the pen was a poll ago */
        int latched, free, vis, still;
        int back;                     /* on its way to the middle, touching */
    } pen;
} D;

static void pen_new(int middle) {
    float x = D.pen.x, y = D.pen.y;
    memset(&D.pen, 0, sizeof(D.pen));
    D.pen.x = middle ? MID_X : x; D.pen.y = middle ? MID_Y : y;
}
void ra_duo_pointer_set(int on) { if (D.pointer != on) { D.pointer = on; pen_new(1); } }

void ra_duo_begin(int on) {
    int sw = D.sw, pn = D.pn, pointer = D.pointer, f2 = D.f2;
    memset(&D, 0, sizeof(D));
    D.on = on; D.sw = sw; D.pn = pn; D.pointer = pointer; D.f2 = f2;
    D.cam = D.tgt = D.home = on != 0;   /* a game starts on the lower screen, where the pen is */
    pen_new(1);
}
void ra_duo_end(void) { ra_duo_begin(0); }
int  ra_duo_on(void) { return D.on; }
void ra_duo_f2_set(int on) { D.f2 = on; }
int  ra_duo_f2(void) { return D.f2; }
int  ra_duo_seen(void) { return D.sw + 4 * D.pn; }
void ra_duo_seen_set(int seen) { D.sw = seen & 3; D.pn = seen >> 2 & 3; }

void ra_duo_stopped(void) {
    if (D.l2 && D.held >= HOLD) D.tgt = D.home;
    D.l2 = D.r2 = D.nudge = 0;
    D.cam = D.tgt; D.vel = 0;
    D.stopped = 1;
    pen_new(!D.pointer);
}

/* Circle to rectangle: round near the middle, all four corners at the rim. */
static void place(float x, float y, float *px, float *py) {
    float h = hypotf(x, y);
    *px = MID_X; *py = MID_Y;
    if (h < 0.03f) return;
    float r = powf(fminf(1.0f, h / RIM), 1.15f), c = fmaxf(fabsf(x), fabsf(y)) / h, k = r * (1.0f + (1.0f / c - 1.0f) * r * r) / h;
    *px += fmaxf(-1.0f, fminf(1.0f, x * k)) * EDGE_X;
    *py += fmaxf(-1.0f, fminf(1.0f, y * k)) * EDGE_Y;
}

static int lower(void) { return D.tgt == 1 && D.cam > 0.5; }

static void follow(float x, float y) {
    float tx, ty;
    place(x, y, &tx, &ty);
    if (D.pen.down && !D.pen.free) {
        float dx = tx - D.pen.ax, dy = ty - D.pen.ay, d = hypotf(dx, dy);
        if (d >= FREE) D.pen.free = 1;
        else {
            float f = d <= STICKS ? 0 : (d - STICKS) * FREE / (FREE - STICKS) / d;
            tx = D.pen.ax + dx * f; ty = D.pen.ay + dy * f;
        }
    }
    float d = hypotf(tx - D.pen.x, ty - D.pen.y), a = fminf(1.0f, 0.28f + d / 26.0f);   /* a shaking thumb is smoothed, a quick one followed */
    if (D.pen.back && d > BACK) a = BACK / d;   /* a line the game can follow, not a jump */
    if (d > 0.35f) { D.pen.x += (tx - D.pen.x) * a; D.pen.y += (ty - D.pen.y) * a; }
}

/* As a mouse: slowly for a little push, so that small things can be hit. */
static void push(float x, float y) {
    float h = hypotf(x, y), k = fminf(1.0f, (h - DEAD) / (RIM - DEAD));
    if (h <= DEAD) return;
    k = SPEED * k * k / h;
    D.pen.x = fmaxf(MID_X - EDGE_X, fminf(MID_X + EDGE_X, D.pen.x + x * k));
    D.pen.y = fmaxf(MID_Y - EDGE_Y, fminf(MID_Y + EDGE_Y, D.pen.y + y * k));
    if (D.pen.still < SEEN) D.pen.still = SEEN;
}

static void pen(float x, float y) {
    float r = fminf(1.0f, hypotf(x, y)), was = D.pen.r;
    /* The stick springs back. */
    int fast = was > 0.05f && was - r > was * 0.18f && was - r > 0.016f, shown = lower();
    /* While it touches the pen is one poll late: touch and stick let go together draw nothing back. */
    float sx = D.pen.down ? D.pen.qx : x, sy = D.pen.down ? D.pen.qy : y;
    float ox = D.pen.ox, oy = D.pen.oy;   /* a poll ago: the first bit of the way back can be too small to tell */
    D.pen.ox = D.pen.x; D.pen.oy = D.pen.y;
    D.pen.r = r; D.pen.qx = x; D.pen.qy = y;
    if (r > was + 0.01f) D.pen.back = 0;   /* pushed again */
    if (!shown) {
        if (D.pen.down) D.pen.latched = 1;   /* it stays down where it is while one looks at the upper screen */
        else {
            if (r > 0.35f && D.tgt == 0 && !D.nudge) D.nudge = 1;
            D.pen.late = D.pen.vis = 0;
            if (!D.pointer) { D.pen.x = MID_X; D.pen.y = MID_Y; }
        }
    } else if (D.pointer) {
        D.pen.latched = D.pen.late = 0;
        push(x, y);
        D.pen.vis = D.pen.down || D.pen.still > 0;
    } else {
        /* A quick tap while the stick is let go stays where it was aimed. Anything else goes back with the stick, at once. */
        int tap = D.pen.down && (D.pen.rel || (!D.pen.free && TOUCH_MIN - D.pen.cnt < TAP));
        if (D.pen.latched && r < REST) { D.pen.latched = D.pen.late = 0; D.pen.free = D.pen.back = 1; }   /* after a look at the upper screen */
        if (fast) { if (!D.pen.late) { D.pen.mx = D.pen.down ? D.pen.x : ox; D.pen.my = D.pen.down ? D.pen.y : oy; } D.pen.late = LATE; D.pen.calm = 0; }
        else if (D.pen.late && ++D.pen.calm > 1 && r > 0.06f) D.pen.late = 0;   /* the thumb was only quick */
        else if (D.pen.late && r < REST && !tap) --D.pen.late;
        if (D.pen.down && !tap && D.pen.late && !D.pen.latched) { D.pen.late = 0; D.pen.free = D.pen.back = 1; }
        if (!D.pen.latched && !(tap && D.pen.late)) follow(sx, sy);
        D.pen.vis = r > REST || D.pen.down || D.pen.late || D.pen.still > 0;
    }
    if (D.pen.still > 0) --D.pen.still;
    if (D.pen.want && shown) {
        if (D.pen.down) {   /* again at once (turbo): the game has to see it lifted between */
            if (--D.pen.cnt <= 0) { D.pen.down = 0; D.pen.latched = 0; }
            return;
        }
        if (D.pen.late) { D.pen.x = D.pen.mx; D.pen.y = D.pen.my; }
        D.pen.want = 0; D.pen.down = D.pen.vis = 1; D.pen.cnt = TOUCH_MIN; D.pen.free = D.pen.latched = D.pen.back = 0;
        D.pen.ax = D.pen.x; D.pen.ay = D.pen.y; if (D.pen.still < 24) D.pen.still = 24;
        if (D.pn < TIMES) ++D.pn;
        if (!D.r2) D.pen.rel = 1;   /* a tap shorter than the slide */
    } else if (D.pen.down) {
        if (--D.pen.cnt <= 0 && D.pen.rel) { D.pen.down = D.pen.rel = D.pen.latched = 0; D.pen.still = D.pointer ? SEEN : 10; }
    }
}

void ra_duo_pad(int16_t *pad, int x, int y) {
    if (!D.on) return;
    int l2 = pad[LR_L2] != 0, r2 = pad[LR_R2] || pad[LR_R3];   /* either is the click: R2, or the stick itself */
    pad[LR_L2] = pad[LR_R2] = pad[LR_R3] = 0;
    D.stopped = 0;
    if (l2 && !D.l2) { D.held = 0; D.home = D.tgt; D.tgt = !D.tgt; D.nudge = 0; if (D.sw < TIMES) ++D.sw; }
    if (!l2 && D.l2 && D.held >= HOLD) D.tgt = D.home;
    D.l2 = l2;
    if (r2 && !D.r2) {
        if (D.tgt == 1) { D.pen.want = 1; D.pen.rel = 0; }
        else if (!D.pen.down) D.nudge = 1;
    }
    if (!r2 && D.r2 && (D.pen.want || D.pen.down)) D.pen.rel = 1;
    D.r2 = r2;
    if (D.tgt == 0) D.pen.want = 0;
    float fx = (float)x / 32767.0f, fy = (float)y / 32767.0f;
    if (D.nudge && ++D.nudge > NUDGE) D.nudge = hypotf(fx, fy) > 0.35f && D.tgt == 0 ? NUDGE : 0;
    pen(fx, fy);
}

int16_t ra_duo_pointer(unsigned id) {
    if (id == RETRO_DEVICE_ID_POINTER_PRESSED) return (int16_t)D.pen.down;
    double v = id == RETRO_DEVICE_ID_POINTER_X ? (D.pen.x + 0.5) / 256.0 : id == RETRO_DEVICE_ID_POINTER_Y ? (192.0 + D.pen.y + 0.5) / 384.0 : 0.5;
    return (int16_t)lround((v * 2.0 - 1.0) * 32767.0);
}

void ra_duo_step(double dt) {
    if (!D.on || dt <= 0) return;
    if (D.l2) D.held += dt;
    if (D.cam == D.tgt && D.vel == 0) return;
    if (dt > 0.05) dt = 0.05;
    double x = D.cam - D.tgt, c = D.vel + SWING * x, e = exp(-SWING * dt);   /* exact for any step: a turn half way keeps its swing */
    D.cam = D.tgt + (x + c * dt) * e;
    D.vel = (D.vel - SWING * c * dt) * e;
    if (fabs(D.cam - D.tgt) < 0.0012 && fabs(D.vel) < 0.2) { D.cam = D.tgt; D.vel = 0; }
    D.cam = fmax(0, fmin(1, D.cam));
}

int ra_duo_busy(void) { return D.on && (D.cam != D.tgt || D.vel != 0 || D.pen.vis); }

void ra_duo_look(duo_look_t *o) {
    memset(o, 0, sizeof(*o));
    o->cam = (float)D.cam; o->px = D.pen.x; o->py = D.pen.y;
    o->down = D.pen.down; o->pen = D.pen.down || (D.pen.vis && D.cam > 0.3); o->key = D.l2; o->f2 = D.f2;
    if (D.stopped) return;   /* a picture to keep has no hints in it */
    o->say = D.l2 && D.held >= HOLD ? DUO_SAY_BACK : D.l2 ? DUO_SAY_NONE : D.nudge ? DUO_SAY_BELOW
           : D.tgt == 1 && D.pn < TIMES && (D.pen.vis || D.pn < D.sw || D.sw >= TIMES) ? DUO_SAY_PEN   /* the one used less, or what one is doing */
           : D.sw < TIMES ? DUO_SAY_SWITCH : DUO_SAY_NONE;
}
