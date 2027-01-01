/* SPDX-License-Identifier: AGPL-3.0-only */
/* "Check the controls": what the page finds out about buttons and sticks, and what it says about it (settings_check.h). */
#include "domains/settings/settings_check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI2       6.2831853f
#define HOLD_MS   1200
#define SHOW_MS   220      /* a hold shows from here on */
#define STUCK_MS  10000
#define SAY_MS    2200     /* how long the last button is talked about */
#define REST_OFF  0.065f

static const struct { const char *key, *name; } BTN[CK_N] = {
    {"up", "Up"}, {"down", "Down"}, {"left", "Left"}, {"right", "Right"}, {"a", "A"}, {"b", "B"}, {"x", "X"}, {"y", "Y"},
    {"l1", "L1"}, {"l2", "L2"}, {"r2", "R2"}, {"r1", "R1"}, {"l3", "Left stick"}, {"r3", "Right stick"}, {"menu", "Menu"},
    {"select", "Select"}, {"start", "Start"}, {"f1", "F1"}, {"f2", "F2"}, {"vol+", "Volume +"}, {"vol-", "Volume \xE2\x88\x92"}, {"home", "Home"}};

int ck_id(const char *name) {
    for (int i = 0; i < CK_N; ++i) if (!strcmp(BTN[i].key, name)) return i;
    return -1;
}

const char *ck_name(int id) { return id >= 0 && id < CK_N ? BTN[id].name : "Side switch"; }

void ck_reset(ck_state_t *c, long now) {
    memset(c, 0, sizeof(*c));
    c->last = c->hold = c->ready = -1;
    c->last_t = now - 100000;
    for (int k = 0; k < 2; ++k) { c->s[k].quiet = now; c->s[k].side = -1; }
}

void ck_press(ck_state_t *c, int id, long now) {
    ck_btn_t *b = &c->b[id];
    if (b->down) return;
    b->down = 1;
    b->t0 = now;
    b->n++;
    c->last = id;
    c->last_t = now;
}

void ck_held(ck_state_t *c, int id, long now) { c->b[id].down = 1; c->b[id].t0 = now; }

int ck_release(ck_state_t *c, int id, long now) {
    ck_btn_t *b = &c->b[id];
    if (!b->down) return 0;
    b->down = b->stuck = 0;
    if (c->last_t < now - 900) c->last_t = now - 900;
    int go = c->ready == id;
    c->hold = c->ready = -1;
    return go;
}

void ck_switch(ck_state_t *c, int up, int first, long now) {
    if (first || up == c->sw) { c->sw = up; return; }
    c->sw = up;
    c->sw_seen = 1;
    c->last = CK_SWITCH;
    c->last_t = now;
}

void ck_stick(ck_state_t *c, int right, float x, float y, long now) {
    ck_stick_t *s = &c->s[right];
    float m = hypotf(x, y);
    if (m > 1.0f) { x /= m; y /= m; m = 1.0f; }
    if (hypotf(x - s->x, y - s->y) > 0.02f) s->quiet = now;
    s->x = x;
    s->y = y;
    if (m <= 0.5f) { s->on_edge = 0; return; }
    float a = atan2f(y, x), from = s->on_edge ? s->ang : a, d = remainderf(a - from, PI2);
    s->on_edge = s->moved = 1;
    s->ang = a;
    s->rests = 0;
    s->turn += fabsf(d);
    int n = (int)ceilf(fabsf(d) / (PI2 / CK_BINS) * 1.5f);   /* rolled fast: what lies between two readings counts too */
    if (n < 1) n = 1;
    for (int i = 1; i <= n; ++i) {
        int j = ((int)lroundf((from + d * (float)i / (float)n) / PI2 * CK_BINS) % CK_BINS + CK_BINS) % CK_BINS;
        if (m > s->bin[j]) s->bin[j] = m;
    }
}

static void judge(ck_stick_t *s, long now) {
    if (hypotf(s->x, s->y) < 0.35f && now - s->quiet > 450) { s->rests = 1; s->rx = s->x; s->ry = s->y; }
    uint64_t low = 0;
    int n = 0;
    float a = 0, b = 0;
    for (int i = 0; i < CK_BINS; ++i) {
        if (s->bin[i] >= CK_FULL) continue;
        low |= (uint64_t)1 << i;
        ++n;
        a += cosf((float)i / CK_BINS * PI2);
        b += sinf((float)i / CK_BINS * PI2);
    }
    s->gap = 0;
    s->side = -1;
    s->v = !s->moved ? CK_IDLE : n ? CK_ROLL : CK_OK;
    if (s->turn > 1.5f * PI2 && n > 1) {   /* well past one turn and still not there; reaching it later clears this */
        s->gap = low;
        s->v = CK_SHORT;
        if (hypotf(a, b) / (float)n >= 0.35f) s->side = ((int)lroundf(atan2f(b, a) / (PI2 / 8)) + 8) % 8;
    } else if (s->rests && hypotf(s->rx, s->ry) > REST_OFF) s->v = CK_OFF;
}

int ck_bad(const ck_btn_t *b) { return b->stuck; }
int ck_stick_bad(const ck_state_t *c) { return c->s[0].v >= CK_SHORT || c->s[1].v >= CK_SHORT; }
static int stick_done(const ck_stick_t *s) { return s->v == CK_OK || s->v == CK_SHORT || (s->v == CK_OFF && s->moved); }

int ck_count(const ck_state_t *c) {
    int n = c->sw_seen + stick_done(&c->s[0]) + stick_done(&c->s[1]);
    for (int i = 0; i < CK_N; ++i) n += c->b[i].n > 0;
    return n;
}

int ck_tick(ck_state_t *c, long now) {
    int more = now - c->last_t < SAY_MS + 200, down = 0, one = -1;
    for (int i = 0; i < CK_N; ++i) {
        ck_btn_t *b = &c->b[i];
        if (!b->down) continue;
        if (now - b->t0 > STUCK_MS) b->stuck = 1;
        if (b->stuck) continue;
        more = 1;
        ++down;
        one = i;
    }
    for (int k = 0; k < 2; ++k) { judge(&c->s[k], now); more |= now - c->s[k].quiet < 700; }
    c->hold = c->ready = -1;
    if (down == 1 && c->b[one].n && (one == CK_B || one == CK_HOME || (one == CK_X && ck_stick_bad(c)))) {
        long h = now - c->b[one].t0;
        if (h > SHOW_MS) { c->hold = one; c->hold_p = h >= HOLD_MS ? 1.0f : (float)(h - SHOW_MS) / (HOLD_MS - SHOW_MS); }
        if (h >= HOLD_MS) c->ready = one;
    }
    return more;
}

/* ---- words ---- */

static void add(char *out, size_t cap, const char *s) { size_t n = strlen(out); snprintf(out + n, cap - n, "%s", s); }

static void missing(const ck_state_t *c, char *out, size_t cap) {
    const char *w[CK_TOTAL];
    int n = 0;
    for (int i = 0; i < CK_N; ++i) if (!c->b[i].n) w[n++] = i == CK_L3 ? "left stick press" : i == CK_R3 ? "right stick press" : ck_name(i);
    if (!c->sw_seen) w[n++] = "the side switch";
    if (!stick_done(&c->s[0])) w[n++] = "the left stick";
    if (!stick_done(&c->s[1])) w[n++] = "the right stick";
    for (int i = 0; i < n; ++i) { if (i) add(out, cap, i == n - 1 ? " and " : ", "); add(out, cap, w[i]); }
}

void ck_message(const ck_state_t *c, long now, ck_msg_t *m) {
    int n = ck_count(c), L = c->last;
    memset(m, 0, sizeof(*m));
#define SAY(h, ...) do { snprintf(m->head, sizeof(m->head), "%s", h); snprintf(m->body, sizeof(m->body), __VA_ARGS__); } while (0)
    for (int i = 0; i < CK_N; ++i) if (c->b[i].stuck) {
        SAY(ck_name(i), "It stays down. Clean around it.");
        add(m->head, sizeof(m->head), " is stuck");
        m->warn = 1;
        return;
    }
    if (L == CK_SWITCH && now - c->last_t < SAY_MS) { SAY("Side switch", "Works"); return; }
    if (L >= 0 && L < CK_N && (now - c->last_t < SAY_MS || c->b[L].down)) {
        if (L == CK_L3 || L == CK_R3) { SAY(ck_name(L), "Do you feel it buzz?"); add(m->head, sizeof(m->head), " press"); }
        else if ((L >= CK_L1 && L <= CK_R1) || L == CK_F1 || L == CK_F2) SAY(ck_name(L), "Its light should be on.");
        else SAY(ck_name(L), "Works");
        return;
    }
    if (n == CK_TOTAL) {
        if (ck_stick_bad(c)) SAY("Buttons are fine", "Calibrating often helps a stick like this. Hold X to start.");
        else SAY("All fine", "Every button and both sticks work.");
    } else if (CK_TOTAL - n <= 5) { SAY("Almost there", "Still to go: "); missing(c, m->body, sizeof(m->body)); }
    else if (n) SAY("Keep going", "Press what is still dark. Roll both sticks once.");
    else SAY("Press each button", "What works lights up. Roll both sticks once.");
#undef SAY
}

int ck_verdict(const ck_stick_t *s, char *out, size_t cap) {
    static const char *const SIDE[8] = {"right side", "bottom right", "bottom", "bottom left", "left side", "top left", "top", "top right"};
    const char *w;
    switch (s->v) {
    case CK_IDLE: snprintf(out, cap, "Roll it round once"); return 0;
    case CK_ROLL: snprintf(out, cap, "Keep rolling"); return 1;
    case CK_OK:   snprintf(out, cap, "Goes all the way round"); return 1;
    case CK_SHORT:
        if (s->side >= 0) snprintf(out, cap, "Doesn't reach the %s", SIDE[s->side]);
        else snprintf(out, cap, "Doesn't reach the edge");
        return 2;
    default:
        w = fabsf(s->rx) >= fabsf(s->ry) ? (s->rx > 0 ? "to the right" : "to the left") : (s->ry > 0 ? "too low" : "too high");
        snprintf(out, cap, "Rests %s%s", hypotf(s->rx, s->ry) < 0.2f ? "a little " : "far ", w);
        return 2;
    }
}
