/* SPDX-License-Identifier: AGPL-3.0-only */
/* The cases of scripts/test-duo.sh. */
#include "domains/games/retroarch_duo.h"
#include "domains/games/retroarch_abi.h"
#include <math.h>
#include <stdio.h>
static int bad;
static void ok(const char *what, int c) { printf("%s  %s\n", c ? "ok  " : "FAIL", what); bad |= !c; }
static int L2, R2, R3;
static float X, Y;
static duo_look_t at(void) { duo_look_t l; ra_duo_look(&l); return l; }
static void run(int n) {
    while (n--) {
        int16_t pad[16] = {0};
        pad[LR_L2] = (int16_t)L2; pad[LR_R2] = (int16_t)R2; pad[LR_R3] = (int16_t)R3; pad[LR_A] = 1;
        ra_duo_pad(pad, (int)lroundf(X * 32767), (int)lroundf(Y * 32767));
        if (pad[LR_L2] || pad[LR_R2] || pad[LR_R3] || !pad[LR_A]) { printf("FAIL  the game saw a button of ours, or missed its own\n"); bad = 1; }
        ra_duo_step(1 / 60.0);
    }
}
static void fresh(int lower) { ra_duo_seen_set(0); ra_duo_begin(1); L2 = R2 = 0; X = Y = 0; run(1); if (!lower) { L2 = 1; run(2); L2 = 0; run(30); ra_duo_seen_set(0); } }
static int pressed(void) { return ra_duo_pointer(RETRO_DEVICE_ID_POINTER_PRESSED); }
static double core_x(void) { return (ra_duo_pointer(RETRO_DEVICE_ID_POINTER_X) / 32767.0 + 1) * 128; }         /* as the core turns it back */
static double core_y(void) { return (ra_duo_pointer(RETRO_DEVICE_ID_POINTER_Y) / 32767.0 + 1) * 192 - 192; }
static double off(duo_look_t a, duo_look_t b) { return hypot(a.px - b.px, a.py - b.py); }

int main(void) {
    fresh(1); ok("starts on the lower screen, at rest, and says how to switch", at().cam == 1 && at().say == DUO_SAY_SWITCH && !at().pen && !ra_duo_busy());
    X = 0.5f; run(3); ok("the stick pushed: it says how to touch", at().say == DUO_SAY_PEN); X = 0; run(60); L2 = 1; run(2); L2 = 0; run(30); ok("one tap: the top", at().cam == 0 && at().say == DUO_SAY_SWITCH);
    L2 = 1; run(2); L2 = 0; run(30); ok("back: now the pen's turn", at().cam == 1 && at().say == DUO_SAY_PEN);
    fresh(0); ok("at the top, at rest", at().cam == 0 && !at().pen);
    L2 = 1; run(1); ok("it moves at once", at().cam > 0.05f); run(7); ok("nearly there after 0.13 s", at().cam > 0.9f && at().cam < 1);
    L2 = 0; run(12); ok("tap: there, at rest", at().cam == 1 && !ra_duo_busy());
    L2 = 1; run(25); ok("held: a look at the top", at().cam == 0 && at().say == DUO_SAY_BACK); L2 = 0; run(25); ok("let go: back", at().cam == 1);
    fresh(0); L2 = 1; run(4); L2 = 0; run(1);
    float a = at().cam, top = a, jump = 0, was = a;
    L2 = 1; for (int i = 0; i < 30; ++i) { run(1); float c = at().cam; if (c > top) top = c; if (fabsf(c - was) > jump) jump = fabsf(c - was); was = c; if (i == 2) L2 = 0; }
    ok("pressed again half way: turns round, no jump", at().cam == 0 && jump < 0.3f && top < 1);
    for (int i = 0; i < 4; ++i) {
        fresh(1); X = i & 1 ? 0.7071f : -0.7071f; Y = i & 2 ? 0.7071f : -0.7071f; run(30);
        ok("a corner", (i & 1 ? at().px > 250 : at().px < 6) && (i & 2 ? at().py > 186 : at().py < 6));
    }
    fresh(1); X = 0.5f; Y = -0.4f; run(30); duo_look_t p = at(); R2 = 1; run(6);
    ok("touches where it aims, and the core gets that place", pressed() && off(p, at()) < 0.01 && fabs(core_x() - p.px - 0.5) < 0.1 && fabs(core_y() - p.py - 0.5) < 0.1);
    R2 = 0; run(4); R3 = 1; run(6); ok("a press on the stick touches as well", pressed()); R2 = 1; run(3); R3 = 0; run(6); ok("R2 takes over from it", pressed());
    R2 = 0; run(4); ok("lifts", !pressed()); X = Y = 0; run(40); ok("at rest: the middle, not seen", at().px == 128 && at().py == 96 && !at().pen && !ra_duo_busy());
    int lifted = 0, home = 0, late = 0, n = 0, dragged = 0, missed = 0; double line[4] = {0};   /* the stick springs back */
    for (float tau = 12; tau < 70; tau += 9) for (float r = 0.12f; r < 1.05f; r += 0.22f) for (float ph = 0; ph < 16; ph += 4) for (float dir = 0.3f; dir < 6; dir += 1.1f) {
        for (int how = 0; how < 7; ++how) {   /* 0 dragged and held on, 1 a tap meanwhile, 2 not touching, then a late touch, 3.. both let go, the touch 0..3 polls later */
            fresh(1); X = r * cosf(dir); Y = r * sinf(dir);
            if (how == 0 || how > 2) { X /= -2; Y /= -2; run(20); R2 = 1; run(10); X *= -2; Y *= -2; }
            run(25); p = at(); double far = hypot(p.px - 128, p.py - 96); if (how == 1) { R2 = 1; run(1); }
            int rest = 0, back = -1;
            for (int i = 0; i < 90; ++i) {
                float e = r * expf(-((float)i * 16.7f + ph) / tau); X = e * cosf(dir); Y = e * sinf(dir);
                if (how == 1 && i == 4) R2 = 0;
                if (how > 2 && i == how - 3) R2 = 0;
                if (how == 2 && rest == 3) R2 = 1;
                run(1); rest += e < 0.04f;
                double now = hypot(at().px - 128, at().py - 96);
                if (back < 0 && now < 3) back = rest;
                if (how == 0) lifted += !pressed();
                if (how == 1 && pressed() && off(p, at()) > 0.5) ++dragged;
                if (how == 2 && rest == 4 && (!pressed() || off(p, at()) > 2)) ++missed;
                if (how > 2 && pressed()) line[how - 3] = fmax(line[how - 3], off(p, at()));
                if (how == 0 && i == 3 && tau < 40 && far > 20 && now > far - 3) ++late;   /* it has set off */
            }
            if (how == 0) { home += back >= 0 && back <= 9; ++n; }
        }
    }
    printf("      %d ways to let go of the stick; both let go, the touch 0..3 polls later: a line of at most %.0f %.0f %.0f %.0f pixels\n", n, line[0], line[1], line[2], line[3]);
    ok("dragging, the stick let go: it goes back at once, no wait", !late); ok("in the middle with the stick, still touching", home == n && !lifted);
    ok("a tap while the stick is let go is no line", !dragged); ok("a touch a little late lands where it was aimed", !missed); ok("both let go in the same moment: no line", line[0] < 3);
    fresh(1); X = -0.9f; run(20); R2 = 1; run(8); for (int i = 0; i < 15; ++i) { X = -0.9f + 1.8f * (float)i / 14; run(1); } run(12); ok("a quick stroke through the middle goes on", at().px > 235 && pressed());
    fresh(1); X = 0.7f; Y = 0.3f; run(25); p = at(); for (int i = 0; i < 3; ++i) { X *= 0.3f; Y *= 0.3f; run(1); } R2 = 1; run(1); ok("R2 a little after the stick still lands", pressed() && off(p, at()) < 2);
    fresh(1); X = 0.5f; Y = 0.2f; run(20); R2 = 1; run(4); p = at(); double shake = 0; for (int i = 0; i < 60; ++i) { X = 0.5f + 0.03f * sinf((float)i * 2.1f); Y = 0.2f + 0.03f * cosf((float)i * 1.7f); run(1); shake = fmax(shake, off(p, at())); } ok("a shaking thumb draws nothing", shake < 1);
    fresh(1); X = 0.5f; run(25); R2 = 1; run(8); p = at(); L2 = 1; run(40); X = -0.9f; run(10); ok("touching, a look at the top: it stays down", pressed() && off(p, at()) < 1); L2 = 0; run(30); ok("and is still there", pressed() && off(p, at()) < 1); X = 0; run(20); ok("and goes along once the stick is let go", pressed() && fabsf(at().px - 128) < 3);
    fresh(0); X = 0.9f; R2 = 1; run(30); ok("at the top nothing is touched, and it says where the pen is", !pressed() && at().cam == 0 && at().say == DUO_SAY_BELOW); R2 = 0; X = 0; run(120); ok("for a moment", at().say == DUO_SAY_SWITCH);
    fresh(1); R2 = 1; run(5); X = 0.8f; run(20); X = 0; float step = 0, last = at().px; for (int i = 0; i < 40; ++i) { run(1); step = fmaxf(step, fabsf(at().px - last)); last = at().px; } ok("touching, the stick let go: back to the middle in small steps", pressed() && fabsf(last - 128) < 3 && step <= 16.5f);
    X = -0.8f; run(30); ok("pushed again with R2 still held: it leads the pen", pressed() && at().px < 60); R2 = 0; X = 0; run(40); ok("let go: in the middle", !pressed() && fabsf(at().px - 128) < 2);
    fresh(0); L2 = 1; run(1); R2 = 1; run(1); R2 = L2 = 0; int seen = 0; for (int i = 0; i < 20; ++i) { run(1); seen += pressed(); } ok("a tap during the slide is not lost", seen >= 3 && seen < 8 && !pressed());
    fresh(1); int taps = 0, before = 0; for (int i = 0; i < 60; ++i) { R2 = i % 4 < 2; run(1); taps += pressed() && !before; before = pressed(); } ok("turbo: taps, not one long touch", taps >= 10);
    fresh(1); X = 0.5f; R2 = 1; run(20); ra_duo_stopped(); ok("the menu: nothing held, nothing half done, no hints in the picture", !pressed() && !at().pen && at().say == DUO_SAY_NONE && at().cam == 1);
    fresh(0); L2 = 1; run(30); ra_duo_stopped(); ok("the menu during a look: back where one was", at().cam == 0);
    fresh(0); for (int i = 0; i < 8; ++i) { L2 = i & 1; run(30); L2 = 0; run(30); R2 = 1; run(5); R2 = 0; run(5); }
    ok("after three times the strip is quiet", (ra_duo_seen() & 3) == 3); int k = ra_duo_seen(); ra_duo_begin(1); ok("also in the next game", ra_duo_seen() == k);
    fresh(1); X = 0.19f; run(40); p = at(); ok("a little push near the middle: nearly an even way", p.px - 128 > 17 && p.px - 128 < 23); X = 1; run(40); ok("the rim still reaches the edge", at().px > 250); X = 0; run(40);
    ra_duo_pointer_set(1); fresh(1); ok("pointer: hidden until it is moved", !at().pen); X = 0.9f; run(20); X = 0; run(5); p = at(); ok("the stick pushes it", p.px > 160 && p.pen); run(60); ok("let go: it stays", off(p, at()) < 0.01);
    X = 0.25f; run(20); ok("a little push is slow", at().px - p.px > 0.5f && at().px - p.px < 8); X = 0; run(130); ok("it hides at rest, and nothing is drawn for it", !at().pen && !ra_duo_busy()); p = at();
    R2 = 1; run(4); ok("and touches where it was", pressed() && off(p, at()) < 0.01); X = -0.9f; run(30); ok("drags", pressed() && at().px < p.px - 50); R2 = 0; X = 0; run(5); ok("lifts", !pressed()); p = at();
    L2 = 1; run(40); L2 = 0; run(30); ok("a look at the top: still there", off(p, at()) < 0.01); ra_duo_stopped(); run(2); ok("the menu: still there", off(p, at()) < 0.01);
    X = Y = 1; run(200); ok("the edge holds it", at().px > 250 && at().px < 256 && at().py > 186 && at().py < 192); X = Y = 0;
    ra_duo_pointer_set(0); run(5); ok("the other way again: in the middle", fabsf(at().px - 128) < 1);
    ra_duo_end(); int16_t pad[16] = {0}; pad[LR_L2] = pad[LR_R3] = 1; ra_duo_pad(pad, 0, 0); ok("other consoles keep their buttons", pad[LR_L2] && pad[LR_R3] && !ra_duo_busy());
    puts(bad ? "FAILED" : "ALL PASSED");
    return bad;
}
