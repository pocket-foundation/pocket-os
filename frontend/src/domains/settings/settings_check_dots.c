/* SPDX-License-Identifier: AGPL-3.0-only */
/* "Check the controls" in the new look (settings_check.h): the handheld as flat tiles with dots; only the cross, A B X Y and
 * the sticks are solid. What works takes the chosen fill, a button that is down has the orange spark, and the ring of dots
 * round a stick fills where the stick has been. The parts and their places are those of settings_check_draw.c. */
#include "domains/settings/settings_check.h"
#include "domains/settings/settings_dots.h"
#include "core/dots.h"
#include "core/draw.h"
#include "core/ui.h"

#include <math.h>

#define PI2 6.2831853f
static const int STICK[2][2] = {{232, 508}, {792, 508}}, PADX = 186, PADY = 254, ABX = 838, ABY = 254, OFF = 64;

static SDL_Color ink(const theme_t *th, const ck_btn_t *b) { return ck_bad(b) ? th->danger_ink : b->n ? th->text : th->muted; }

/* A flat key. Returns the colour of what is written on it. */
static SDL_Color key(SDL_Renderer *r, const theme_t *th, const ck_btn_t *b, SDL_Rect q, int rad) {
    draw_rrect(r, q.x, q.y, q.w, q.h, rad, ck_bad(b) ? th->danger : b->n ? th->inv_fill : th->surface_2);
    return ck_bad(b) ? th->danger_fg : b->n ? th->inv_fg : th->muted;
}
static void spark(SDL_Renderer *r, const ck_btn_t *b, int x, int y) { if (b->down) draw_disc(r, x, y, 12, DOTS_LIVE); }

void ck_dots_base(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    settings_dots_page(ctx, r, "Check the controls", NULL);
    draw_rrect(r, 40, 134, 944, 566, 28, th->surface);
    for (int k = 0; k < 2; ++k) draw_disc(r, STICK[k][0], STICK[k][1], 216, th->bg);
    draw_rrect(r, PADX - 100, PADY - 39, 200, 78, 18, th->bg);
    draw_rrect(r, PADX - 39, PADY - 100, 78, 200, 18, th->bg);
    static const int D[4][2] = {{0, -1}, {-1, 0}, {1, 0}, {0, 1}};
    for (int i = 0; i < 4; ++i) draw_disc(r, ABX + D[i][0] * OFF, ABY + D[i][1] * OFF, 96, th->bg);
}

static void top(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, const ck_state_t *c) {
    static const int X[4][2] = {{88, 152}, {246, 110}, {668, 110}, {784, 152}};
    for (int k = 0; k < 4; ++k) {
        const ck_btn_t *b = &c->b[CK_L1 + k];
        SDL_Color on = key(r, th, b, (SDL_Rect){X[k][0], 80, X[k][1], 46}, 14);
        ck_text(ctx, r, ck_name(CK_L1 + k), X[k][0] + X[k][1] / 2, 110, 20, FONT_SEMIBOLD, on, 0);
        spark(r, b, X[k][0] + X[k][1] - 18, 103);
    }
}

static void left(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, const ck_state_t *c) {
    static const int Y[3] = {152, 220, 304}, H[3] = {62, 62, 80};
    for (int k = 0; k < 3; ++k) {
        const ck_btn_t *b = &c->b[CK_VOLUP + k];
        SDL_Color on = key(r, th, b, (SDL_Rect){6, Y[k], 28, H[k]}, 10);
        if (k < 2) ck_text(ctx, r, k ? "\xE2\x88\x92" : "+", 20, Y[k] + 39, 22, FONT_BOLD, on, 0);
        spark(r, b, 20, k < 2 ? Y[k] + 52 : Y[k] + 40);
    }
    int v = c->b[CK_VOLUP].n && c->b[CK_VOLDN].n, bad = ck_bad(&c->b[CK_VOLUP]) || ck_bad(&c->b[CK_VOLDN]);
    ck_text(ctx, r, "Vol", 50, 190, 18, FONT_MEDIUM, bad ? th->danger_ink : v ? th->text : th->muted, -1);
    ck_text(ctx, r, "Home", 50, 349, 16, FONT_MEDIUM, ink(th, &c->b[CK_HOME]), -1);
}

static void right(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, const ck_state_t *c) {
    draw_rrect(r, 990, 158, 28, 76, 10, th->surface);
    draw_rrect(r, 993, c->sw ? 161 : 197, 22, 34, 8, c->sw_seen ? th->inv_fill : th->muted);
    draw_rrect(r, 990, 274, 28, 84, 10, th->surface);   /* power is not tested here */
    ck_text(ctx, r, "Switch", 974, 174, 16, FONT_MEDIUM, c->sw_seen ? th->text : th->muted, 1);
    ck_text(ctx, r, "Power", 974, 342, 16, FONT_MEDIUM, th->muted, 1);
}

static void cross(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, const ck_state_t *c) {
    static const int ID[4] = {CK_UP, CK_DOWN, CK_LEFT, CK_RIGHT}, D[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
    (void)th;
    ck_cross(r, c, PADX, PADY, ui_light());
    for (int i = 0; i < 4; ++i) {
        const ck_btn_t *b = &c->b[ID[i]];
        int ux = D[i][0], uy = D[i][1], lit = (b->n > 0) != ui_light();
        for (int k = 0; k < 6; ++k) {   /* an arrow of six dots, 1 2 3 */
            static const int A[6][2] = {{2, 0}, {1, -1}, {1, 1}, {0, -2}, {0, 0}, {0, 2}};
            int a = A[k][0] * 7 - 7, o = A[k][1] * 4;
            draw_disc(r, PADX + ux * (66 + a) + (uy ? o : 0), PADY - 7 + uy * (66 + a) + (ux ? o : 0) + (b->down ? 4 : 0), 6,
                      b->down ? DOTS_LIVE : lit ? CK_INK : CK_CREAM);
        }
        if (ck_bad(b)) ck_mark(ctx, r, PADX + ux * 92 + (uy ? 30 : 0), PADY - 7 + uy * 88 - (ux ? 34 : 0));
    }
}

static void abxy(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c) {
    static const int B[4][3] = {{CK_X, 0, -1}, {CK_Y, -1, 0}, {CK_A, 1, 0}, {CK_B, 0, 1}};
    for (int i = 0; i < 4; ++i) {
        const ck_btn_t *b = &c->b[B[i][0]];
        int x = ABX + B[i][1] * OFF, y = ABY + B[i][2] * OFF, d = b->down != 0, lit = (b->n > 0) != ui_light();
        SDL_Texture *t = ck_pic(P_ROUND + lit + 2 * d);
        Uint8 v = lit && ui_light() ? CK_WAIT : 255;
        if (t) SDL_SetTextureColorMod(t, v, v, v);
        ck_put(r, P_ROUND + lit + 2 * d, x, y, 58, 56);
        if (t) SDL_SetTextureColorMod(t, 255, 255, 255);
        dots_caps(r, ck_name(B[i][0]), x, y - 14 + (d ? 6 : 0) - 5, 4, lit ? CK_INK : CK_CREAM, DOTS_CENTER);
        spark(r, b, x, y + 24);
        if (ck_bad(b)) ck_mark(ctx, r, x + 32, y - 38);
    }
}

static void small(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, const ck_state_t *c, int first, int n) {
    for (int k = 0; k < n; ++k) {
        const ck_btn_t *b = &c->b[first + k];
        int f = first == CK_F1, x = f ? 454 + 116 * k : 434 + 78 * k, y = f ? 172 : 626, w = f ? 84 : 46, h = f ? 34 : 46;
        key(r, th, b, (SDL_Rect){x - w / 2, y - h / 2, w, h}, h / 2);
        spark(r, b, x, y);
        ck_text(ctx, r, ck_name(first + k), x, y + (f ? 42 : 48), 18, FONT_MEDIUM, ink(th, b), 0);
    }
}

static void stick(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, const ck_state_t *c, int k) {
    const ck_stick_t *s = &c->s[k];
    const ck_btn_t *b = &c->b[k ? CK_R3 : CK_L3];
    int cx = STICK[k][0], cy = STICK[k][1], push = hypotf(s->x, s->y) > 0.3f;
    float at = atan2f(s->y, s->x), off = atan2f(s->ry, s->rx);
    for (int i = 0; i < CK_BINS; ++i) {
        float a = (float)i / CK_BINS * PI2, v = s->bin[i];
        int bad = (int)(s->gap >> i & 1) || (s->v == CK_OFF && fabsf(remainderf(a - off, PI2)) < 0.3f);
        int live = push && fabsf(remainderf(a - at, PI2)) < 0.2f;
        draw_disc(r, cx + (int)lroundf(cosf(a) * 126), cy + (int)lroundf(sinf(a) * 126), live || bad || v >= CK_FULL ? 11 : v > 0.5f ? 8 : 6,
                  live ? DOTS_LIVE : bad ? th->danger_ink : v >= CK_FULL ? th->text : v > 0.5f ? th->muted : th->control);
    }
    ck_cap(r, s, cx, cy, b->down ? 5 : 0);
    int lx = k ? cx + 134 : cx - 134;
    draw_disc(r, lx, cy - 124, 14, b->down ? DOTS_LIVE : ck_bad(b) ? th->danger_ink : b->n ? th->text : th->control);
    ck_text(ctx, r, k ? "R3" : "L3", lx, cy - 96, 18, FONT_MEDIUM, ink(th, b), 0);
}

void ck_dots_part(app_ctx_t *ctx, SDL_Renderer *r, const ck_state_t *c, int part, const ck_msg_t *m) {
    const theme_t *th = app_theme(ctx);
    switch (part) {
    case B_TOP:   top(ctx, r, th, c); break;
    case B_LEFT:  left(ctx, r, th, c); break;
    case B_RIGHT: right(ctx, r, th, c); break;
    case B_PAD:   cross(ctx, r, th, c); break;
    case B_ABXY:  abxy(ctx, r, c); break;
    case B_F:     small(ctx, r, th, c, CK_F1, 2); break;
    case B_KEYS:  small(ctx, r, th, c, CK_MENU, 3); break;
    case B_MID:   ck_draw_mid(ctx, r, c, m); break;
    case B_S0: case B_S1: stick(ctx, r, th, c, part - B_S0); break;
    case B_V0: case B_V1: ck_draw_verdict(ctx, r, c, part - B_V0); break;
    default:      ck_draw_foot(ctx, r, c);
    }
}
