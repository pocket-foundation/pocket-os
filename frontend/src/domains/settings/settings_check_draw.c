/* SPDX-License-Identifier: AGPL-3.0-only */
/* "Check the controls": the drawing (settings_check.h). Every part is a finished picture (settings_check_pics.c); the screen is
 * cut into parts, and only those whose look changed are drawn again (ck_draw_damage). Measures: docs/controller-test-mock.html. */
#include "domains/settings/settings_check.h"
#include "core/draw.h"
#include "core/ui.h"

#include <math.h>
#include <string.h>

#define PI2 6.2831853f
static const int STICK[2][2] = {{232, 508}, {792, 508}}, PADX = 186, PADY = 254, ABX = 838, ABY = 254, OFF = 64;
static const int SH[4][2] = {{164, 112}, {300, 112}, {724, 112}, {860, 112}};
static const SDL_Color TICK = {0x5b, 0x5c, 0x66, 255}, HOLE = {0x0b, 0x0c, 0x11, 255}, OUTSIDE = {0x7d, 0x7e, 0x87, 255};

void ck_mark(app_ctx_t *ctx, SDL_Renderer *r, int x, int y) {
    draw_disc(r, x, y, 26, CK_YELLOW);
    ck_text(ctx, r, "!", x, y + 7, 20, FONT_BOLD, CK_INK, 0);
}

/* ---- the parts ---- */

static void draw_stick(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c, int k) {
    const ck_stick_t *s = &c->s[k];
    const ck_btn_t *b = &c->b[k ? CK_R3 : CK_L3];
    int cx = STICK[k][0], cy = STICK[k][1], dn = b->down ? 5 : 0;
    ck_ticks(r, s, k, cx, cy);
    float m = fminf(1, hypotf(s->x, s->y)), li = b->down ? 1 : m > 0.18f ? 0.15f + 0.85f * m : 0;
    if (s->v == CK_OK && li < 0.5f) li = 0.5f;
    if (li > 0) {
        SDL_SetTextureAlphaMod(ck_pic(P_RING), (Uint8)(lroundf(li * 16) * 255 / 16));
        ck_put(r, P_RING, cx, cy, 140, 140);
    }
    ck_cap(r, s, cx, cy, dn);
    int lx = k ? cx + 134 : cx - 134;
    draw_disc(r, lx, cy - 124, 14, ck_bad(b) ? CK_YELLOW : b->n ? CK_CREAM : TICK);
    ck_text(ctx, r, k ? "R3" : "L3", lx, cy - 96, 18, FONT_SEMIBOLD, ck_bad(b) ? CK_YELLOW : b->n ? CK_CREAM : CK_DIM, 0);
}
static void draw_l(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) { draw_stick(ctx, r, c, 0); }
static void draw_r(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) { draw_stick(ctx, r, c, 1); }

static void draw_abxy(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) {
    static const struct { int id, x, y; SDL_Color ink; } B[4] = {{CK_X, 0, -1, {0x22, 0x24, 0x2c, 255}}, {CK_Y, -1, 0, {0x22, 0x24, 0x2c, 255}},
                                                                {CK_A, 1, 0, {0xfd, 0xf0, 0xea, 255}}, {CK_B, 0, 1, {0x0f, 0x24, 0x10, 255}}};
    for (int i = 0; i < 4; ++i) {
        const ck_btn_t *b = &c->b[B[i].id];
        int x = ABX + B[i].x * OFF, y = ABY + B[i].y * OFF, d = b->down != 0;
        ck_put(r, !b->n ? P_ROUND + 2 * d : B[i].id == CK_A ? P_ROUND + 4 + d : B[i].id == CK_B ? P_ROUND + 6 + d : P_ROUND + 1 + 2 * d, x, y, 58, 56);
        ck_text(ctx, r, ck_name(B[i].id), x, y + 11 - (d ? 2 : 8), 31, FONT_BOLD, b->n ? B[i].ink : CK_MUTED, 0);
        if (ck_bad(b)) ck_mark(ctx, r, x + 32, y - 38);
    }
}

static void draw_cross(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) {
    static const int ID[4] = {CK_UP, CK_DOWN, CK_LEFT, CK_RIGHT}, D[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
    int cy = PADY - 7;
    ck_cross(r, c, PADX, PADY, 0);
    for (int i = 0; i < 4; ++i) {
        const ck_btn_t *b = &c->b[ID[i]];
        int ux = D[i][0], uy = D[i][1];
        float ax = (float)(PADX + ux * 66), ay = (float)(cy + uy * 66 + (b->down ? 4 : 0));
        draw_tri(r, ax + (float)(ux * 10), ay + (float)(uy * 10), ax - (float)(ux * 7 + uy * 11), ay - (float)(uy * 7 + ux * 11),
                 ax - (float)(ux * 7 - uy * 11), ay - (float)(uy * 7 - ux * 11), b->n ? CK_INK : CK_MUTED);
        if (ck_bad(b)) ck_mark(ctx, r, PADX + ux * 92 + (uy ? 30 : 0), cy + uy * 88 - (ux ? 34 : 0));
    }
}

static void draw_f(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) {
    for (int k = 0; k < 2; ++k) {
        const ck_btn_t *b = &c->b[CK_F1 + k];
        int x = k ? 570 : 454, y = 174;
        if (b->down) ck_put(r, P_GLOW, x, y, 68, 36);
        ck_put(r, P_PILL + (b->n > 0) + 2 * (b->down != 0), x, y, 56, 28);
        ck_text(ctx, r, k ? "F2" : "F1", x, y + 43, 18, FONT_SEMIBOLD, b->n ? CK_CREAM : CK_DIM, 0);
        if (ck_bad(b)) ck_mark(ctx, r, x + 44, y - 18);
    }
}

static void draw_keys(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) {
    for (int k = 0; k < 3; ++k) {
        const ck_btn_t *b = &c->b[CK_MENU + k];
        int x = 434 + 78 * k, y = 626;
        ck_put(r, P_SMALL + (b->n > 0) + 2 * (b->down != 0), x, y, 36, 35);
        ck_text(ctx, r, ck_name(CK_MENU + k), x, y + 48, 18, FONT_SEMIBOLD, b->n ? CK_CREAM : CK_DIM, 0);
        if (ck_bad(b)) ck_mark(ctx, r, x + 22, y - 24);
    }
}

/* What sticks out behind the case is cut off at its edge. Returns 0 = nothing of it to draw. */
static int behind(SDL_Renderer *r, SDL_Rect edge, SDL_Rect *was, SDL_bool *had) {
    *had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, was);
    if (*had && !SDL_IntersectRect(was, &edge, &edge)) return 0;
    SDL_RenderSetClipRect(r, &edge);
    return 1;
}
static void front(SDL_Renderer *r, const SDL_Rect *was, SDL_bool had) { SDL_RenderSetClipRect(r, had ? was : NULL); }

static void draw_top(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) {
    SDL_Rect was;
    SDL_bool had;
    if (!behind(r, (SDL_Rect){0, 70, 1024, 63}, &was, &had)) return;
    for (int k = 0; k < 4; ++k) {
        const ck_btn_t *b = &c->b[CK_L1 + k];
        int one = k == 0 || k == 3, x = SH[k][0], y = SH[k][1], d = b->down ? 7 : 0;
        if (d && ck_pic(P_GLOW)) {
            SDL_SetTextureAlphaMod(ck_pic(P_GLOW), 204);
            SDL_RenderCopy(r, ck_pic(P_GLOW), NULL, &(SDL_Rect){x - (one ? 100 : 78), y - 34, one ? 200 : 156, 72});
            SDL_SetTextureAlphaMod(ck_pic(P_GLOW), 255);
        }
        ck_put(r, (one ? P_SH1 : P_SH2) + (b->n > 0) + 2 * (d > 0), x, y + d, one ? 88 : 67, 40);
        ck_text(ctx, r, ck_name(CK_L1 + k), x, y + (d ? 11 : -1), 20, FONT_BOLD, b->n ? CK_INK : CK_MUTED, 0);
        if (ck_bad(b)) ck_mark(ctx, r, x + (one ? 62 : 42), y - 22);
    }
    front(r, &was, had);
}

static void draw_left(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) {
    static const int Y[3] = {186, 254, 344}, MARK[3] = {180, 254, 324};
    SDL_Rect was;
    SDL_bool had;
    if (behind(r, (SDL_Rect){0, 140, 41, 300}, &was, &had)) for (int k = 0; k < 3; ++k) {
        const ck_btn_t *b = &c->b[CK_VOLUP + k];
        int x = 34 + (b->down ? 7 : 0);
        ck_put(r, (k == 2 ? P_HOME : P_SIDE) + (b->n > 0), x, Y[k], 30, k == 2 ? 47 : 42);
        if (k < 2) ck_text(ctx, r, k ? "\xE2\x88\x92" : "+", x - 7, Y[k] + 2, 22, FONT_BOLD, b->n ? CK_INK : CK_MUTED, 0);
    }
    front(r, &was, had);
    ck_text(ctx, r, "Vol", 50, 226, 18, FONT_SEMIBOLD, c->b[CK_VOLUP].n && c->b[CK_VOLDN].n ? CK_CREAM : CK_DIM, -1);
    ck_text(ctx, r, "Home", 47, 350, 16, FONT_SEMIBOLD, c->b[CK_HOME].n ? CK_CREAM : CK_DIM, -1);
    for (int k = 0; k < 3; ++k) if (ck_bad(&c->b[CK_VOLUP + k])) ck_mark(ctx, r, 62, MARK[k]);
}

static void draw_right(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) {
    SDL_Rect was;
    SDL_bool had;
    if (behind(r, (SDL_Rect){984, 140, 40, 300}, &was, &had)) {
        draw_rrect(r, 964, 158, 40, 76, 10, HOLE);
        ck_put(r, P_KNOB + c->sw_seen, 990, 196 + (c->sw ? -18 : 18), 30, 26);
        if (ck_pic(P_SIDE)) SDL_SetTextureAlphaMod(ck_pic(P_SIDE), 140);   /* power is not tested here */
        ck_put(r, P_SIDE, 990, 316, 30, 42);
        if (ck_pic(P_SIDE)) SDL_SetTextureAlphaMod(ck_pic(P_SIDE), 255);
    }
    front(r, &was, had);
    ck_text(ctx, r, "Power", 974, 322, 16, FONT_SEMIBOLD, OUTSIDE, 1);
    ck_text(ctx, r, "Switch", 974, 174, 16, FONT_SEMIBOLD, c->sw_seen ? CK_CREAM : CK_DIM, 1);
}

static ck_msg_t g_msg;
static void draw_mid(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) { ck_draw_mid(ctx, r, c, &g_msg); }
static void draw_v0(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) { ck_draw_verdict(ctx, r, c, 0); }
static void draw_v1(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) { ck_draw_verdict(ctx, r, c, 1); }

static const struct { SDL_Rect r; void (*draw)(app_ctx_t *, SDL_Renderer *, const ck_state_t *); } BOX[B_N] = {
    {{0, 70, 1024, 64}, draw_top}, {{0, 140, 92, 256}, draw_left}, {{914, 150, 110, 210}, draw_right}, {{68, 138, 236, 240}, draw_cross},
    {{716, 130, 250, 248}, draw_abxy}, {{386, 138, 252, 84}, draw_f}, {{396, 590, 232, 92}, draw_keys}, {{378, 226, 268, 346}, draw_mid},
    {{78, 362, 308, 292}, draw_l}, {{638, 362, 308, 292}, draw_r}, {{78, 654, 306, 32}, draw_v0}, {{640, 654, 306, 32}, draw_v1}, {{0, 706, 1024, 62}, ck_draw_foot}};

static uint64_t mix(uint64_t h, const void *p, size_t n) {
    for (const unsigned char *q = p, *e = q + n; q < e; ++q) h = (h ^ *q) * 1099511628211u;
    return h;
}

static void keys(const ck_state_t *c, long now, uint64_t k[B_N]) {   /* another number = that part looks different */
    static const signed char IN[7][4] = {{CK_L1, CK_L2, CK_R2, CK_R1}, {CK_VOLUP, CK_VOLDN, CK_HOME, -1}, {-1, -1, -1, -1}, {CK_UP, CK_DOWN, CK_LEFT, CK_RIGHT},
                                         {CK_A, CK_B, CK_X, CK_Y}, {CK_F1, CK_F2, -1, -1}, {CK_MENU, CK_SELECT, CK_START, -1}};
    char s[64];
    int n = ck_count(c);
    for (int i = 0; i < B_N; ++i) k[i] = 1469598103934665603u;
    for (int i = 0; i < 7; ++i) for (int j = 0; j < 4 && IN[i][j] >= 0; ++j) {
        const ck_btn_t *b = &c->b[IN[i][j]];
        k[i] = (k[i] ^ (uint64_t)((b->n > 0) + 2 * (b->down != 0) + 4 * ck_bad(b))) * 1099511628211u;
    }
    k[B_RIGHT] = (uint64_t)(c->sw + 2 * c->sw_seen);
    ck_message(c, now, &g_msg);
    k[B_MID] = mix(mix(k[B_MID], &g_msg, sizeof(g_msg)), &n, sizeof(n));
    for (int i = 0; i < 2; ++i) {
        const ck_stick_t *t = &c->s[i];
        const ck_btn_t *b = &c->b[i ? CK_R3 : CK_L3];
        int v[7] = {(int)lroundf(t->x * 100), (int)lroundf(t->y * 100), t->v, (b->n > 0) + 2 * (b->down != 0) + 4 * ck_bad(b), 0, 0, 0};
        for (int j = 0; j < CK_BINS; ++j) v[4] += (int)(t->bin[j] * 50);
        if (t->v == CK_OFF) { v[5] = (int)lroundf(t->rx * 50); v[6] = (int)lroundf(t->ry * 50); }
        k[B_S0 + i] = mix(mix(k[B_S0 + i], v, sizeof(v)), &t->gap, sizeof(t->gap));
        memset(s, 0, sizeof(s));
        ck_verdict(t, s, sizeof(s));
        k[B_V0 + i] = mix(k[B_V0 + i], s, sizeof(s));
    }
    int f[4] = {c->hold, c->ready, c->hold >= 0 ? (int)(c->hold_p * 300) : 0, ck_stick_bad(c) + 2 * c->b[CK_B].stuck};
    k[B_FOOT] = mix(k[B_FOOT], f, sizeof(f));
}

static uint64_t g_key[B_N];

int ck_draw_damage(const ck_state_t *c, long now, SDL_Rect *out) {
    uint64_t k[B_N];
    int n = 0;
    keys(c, now, k);
    for (int i = 0; i < B_N; ++i) {
        if (k[i] == g_key[i]) continue;
        g_key[i] = k[i];
        if (n < SCREEN_DAMAGE_MAX) out[n++] = BOX[i].r;
        else SDL_UnionRect(&out[n - 1], &BOX[i].r, &out[n - 1]);
    }
    if (!n) out[n++] = (SDL_Rect){0, 0, 1, 1};   /* nothing new: the picture stays */
    return n;
}

void ck_draw(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c, long now) {
    SDL_Rect clip = {0, 0, SCREEN_W, SCREEN_H};
    ck_load(ctx, r);
    if (SDL_RenderIsClipEnabled(r)) SDL_RenderGetClipRect(r, &clip);
    if (clip.w * clip.h >= SCREEN_W * (SCREEN_H - TOPBAR_H)) keys(c, now, g_key);
    if (ui_dots()) {
        ck_dots_base(ctx, r);
        for (int i = 0; i < B_N; ++i) if (SDL_HasIntersection(&clip, &BOX[i].r)) ck_dots_part(ctx, r, c, i, &g_msg);
        return;
    }
    SDL_Rect deck = {0, TOPBAR_H, SCREEN_W, 706 - TOPBAR_H}, d;
    if (ck_pic(P_DECK) && SDL_IntersectRect(&clip, &deck, &d)) SDL_RenderCopy(r, ck_pic(P_DECK), &d, &d);
    for (int i = 0; i < B_N; ++i) if (SDL_HasIntersection(&clip, &BOX[i].r)) BOX[i].draw(ctx, r, c);
}
