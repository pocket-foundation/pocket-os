/* SPDX-License-Identifier: AGPL-3.0-only */
/* "Check the controls": what the page finds out and says (scripts/test-controls.sh). settings_check_judge.c alone, with
 * made-up presses, sticks and time. */
#include "domains/settings/settings_check.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static ck_state_t S;
static long T;
static int bad;
static void ok(int good, const char *what) {
    ck_msg_t m; char a[64], b[64];
    ck_message(&S, T, &m); ck_verdict(&S.s[0], a, sizeof(a)); ck_verdict(&S.s[1], b, sizeof(b));
    printf("%s %s\n", good ? "ok  " : "FAIL", what);
    if (!good) printf("      %d | %s | %s | %s | %s\n", ck_count(&S), m.head, m.body, a, b);
    bad |= !good;
}
static void go(long ms) { for (long e = T + ms; T < e; T += 10) ck_tick(&S, T); }
static void tap(const char *k) { ck_press(&S, ck_id(k), T); go(70); ck_release(&S, ck_id(k), T); go(60); }
static void roll(int k, float turns, float left, float rx, float ry) {   /* left: how far it gets on that side */
    for (int i = 0; i <= (int)(turns * 90); ++i) {
        float a = (float)i / 90 * 6.2831853f, m = cosf(a) < -0.7f ? left : 1;
        ck_stick(&S, k, cosf(a) * m, sinf(a) * m, T); go(10);
    }
    ck_stick(&S, k, rx, ry, T); go(600);
}
static int says(const char *head, const char *body) { ck_msg_t m; ck_message(&S, T, &m); return !strcmp(m.head, head) && (!body || !strcmp(m.body, body)); }
static int stick(int k, const char *w) { char a[64]; ck_verdict(&S.s[k], a, sizeof(a)); return !strcmp(a, w); }
static void all(const char *but) {
    static const char *const K[] = {"up", "down", "left", "right", "a", "b", "x", "y", "l1", "l2", "r2", "r1", "l3", "r3", "select", "menu", "start", "f1", "f2", "vol+", "vol-", "home"};
    for (size_t i = 0; i < sizeof(K) / sizeof(K[0]); ++i) if (!strstr(but, K[i])) tap(K[i]);
}

int main(void) {
    T = 1000; ck_reset(&S, T); go(100);
    ok(says("Press each button", NULL) && ck_count(&S) == 0 && ck_id("fn") < 0, "the start");
    ck_held(&S, CK_A, T); go(300); ck_release(&S, CK_A, T); go(100);
    ok(ck_count(&S) == 0, "the A that opened the page does not count");
    tap("a"); ok(says("A", "Works"), "one press");
    tap("a"); ok(says("A", "Works") && ck_count(&S) == 1, "the same again");
    tap("f1"); ok(says("F1", "Its light should be on."), "a key with a light");
    go(3000); ok(says("Keep going", NULL), "then what is next");
    ck_switch(&S, 1, 1, T); go(100); ok(ck_count(&S) == 2, "where the switch stands at first is no flip");
    ck_switch(&S, 0, 0, T); go(100); ok(ck_count(&S) == 3 && says("Side switch", "Works"), "a flip is");

    T = 1000; ck_reset(&S, T); all("home r2"); roll(0, 2.6f, 1, 0, 0); roll(1, 2.6f, 1, 0.03f, 0.02f); go(3000);
    ok(ck_count(&S) == 22 && says("Almost there", "Still to go: R2, Home and the side switch"), "almost there names what is left");
    ok(stick(0, "Goes all the way round") && stick(1, "Goes all the way round"), "two good sticks");
    tap("r2"); tap("home"); ck_switch(&S, 1, 0, T); go(3000);
    ok(ck_count(&S) == CK_TOTAL && says("All fine", NULL), "all fine");
    ck_reset(&S, T); roll(0, 1.8f, 0.7f, 0, 0); roll(0, 1.1f, 1, 0, 0); ok(stick(0, "Goes all the way round"), "a careless roll, then a good one: fine");

    roll(0, 2.8f, 1, 0, 0);
    ok(stick(0, "Goes all the way round"), "rolled more: still fine");
    T = 1000; ck_reset(&S, T); all(""); ck_switch(&S, 1, 0, T); roll(1, 2.6f, 1, 0, 0); roll(0, 1.2f, 0.7f, 0, 0);
    ok(stick(0, "Keep rolling"), "one round, a side missed: not judged yet");
    roll(0, 0.6f, 0.7f, 0, 0); go(3000);
    ok(stick(0, "Doesn't reach the left side") && says("Buttons are fine", NULL), "still missed: said so");
    ck_press(&S, CK_X, T); go(700); ok(S.hold == CK_X && S.ready < 0, "X held: on the way to calibrating");
    go(700); ok(S.ready == CK_X && ck_release(&S, CK_X, T) == 1, "long enough, let go: go");
    T = 1000; ck_reset(&S, T); roll(1, 2.6f, 1, 0.13f, 0.02f); ok(stick(1, "Rests a little to the right"), "rests off centre");
    ck_reset(&S, T); ck_stick(&S, 0, 0.02f, -0.3f, T); go(600); ok(stick(0, "Rests far too high"), "drifts without being touched");

    T = 1000; ck_reset(&S, T); ck_press(&S, CK_B, T); go(1000); ok(ck_release(&S, CK_B, T) == 0, "B let go too early: stay");
    go(100); ck_press(&S, CK_B, T); go(1300); ok(ck_release(&S, CK_B, T) == 1, "held long enough: leave");
    ck_reset(&S, T); ck_press(&S, CK_B, T); ck_press(&S, CK_Y, T); go(1500); ok(ck_release(&S, CK_B, T) == 0, "not while another button is down");
    ck_reset(&S, T); ck_press(&S, CK_X, T); go(1500); ok(ck_release(&S, CK_X, T) == 0, "X does nothing with good sticks");
    ck_reset(&S, T); ck_held(&S, CK_B, T); go(10100); ok(says("B is stuck", NULL), "B stuck since before the page opened");
    ck_press(&S, CK_HOME, T); go(1300); ok(ck_release(&S, CK_HOME, T) == 1, "then Home leaves");
    ck_release(&S, CK_B, T); go(50); ok(!says("B is stuck", NULL), "loose again");

    ck_reset(&S, T); for (int k = 0; k < 5; ++k) tap("y");
    ok(says("Y", "Works") && ck_count(&S) == 1, "pressed five times: works, nothing asked");
    return bad;
}
