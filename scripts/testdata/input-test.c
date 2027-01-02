/* SPDX-License-Identifier: AGPL-3.0-only */
/* The cases of scripts/test-input.sh. */
#include "domains/games/retroarch_input.h"
#include "domains/games/retroarch_abi.h"
#include "domains/games/retroarch_turbo.h"
#include "domains/games/retroarch_duo.h"
#include <SDL.h>
#include <stdio.h>
static Uint8 K[SDL_NUM_SCANCODES];
const Uint8 *fake_keys(int *n) { (void)n; return K; }
int fake_none(void) { return 0; }
static int bad;
static void want(const char *what, unsigned id, int on) {
    int v = ra_in_state(0, RETRO_DEVICE_JOYPAD, 0, id);
    if (v != on) { printf("FAIL  %s\n", what); bad = 1; }
}
#define A K[SDL_SCANCODE_Z]
#define B K[SDL_SCANCODE_X]
#define RIGHT K[SDL_SCANCODE_RIGHT]
#define X K[SDL_SCANCODE_C]
#define F1 K[SDL_SCANCODE_F1]
static void is(const char *what, int v, int w) { if (v != w) { printf("FAIL  %s: %d, not %d\n", what, v, w); bad = 1; } }
static int run(int n, unsigned id) {   /* presses the game sees in n frames */
    int k = 0, was = 1;
    while (n--) { ra_turbo_tick(); ra_in_poll(); int v = ra_in_state(0, RETRO_DEVICE_JOYPAD, 0, id); k += v && !was; was = v; }
    return k;
}
static void turbo(void) {
    A = B = RIGHT = 0; ra_in_begin("snes"); run(3, LR_A);
    for (int i = 0; i < 20; ++i) { F1 = 1; run(4, LR_A); F1 = 0; run(4, LR_A); }
    is("the key alone starts nothing", (int)ra_turbo_on(), 0); is("it says how", ra_turbo_event(), RA_TB_HOWTO);
    A = 1; run(5, LR_A); F1 = 1; run(5, LR_A); F1 = 0; run(2, LR_A); is("A held, then the key bumped", (int)ra_turbo_on(), 0); A = 0; run(2, LR_A);
    F1 = 1; run(3, LR_A); A = 1; RIGHT = 1; run(3, LR_A); want("walking meanwhile", LR_RIGHT, 1); A = 0; run(2, LR_A); F1 = 0; run(2, LR_A);
    is("key + A", (int)ra_turbo_on(), 1 << LR_A); is("it says so", ra_turbo_event(), RA_TB_CHANGED);
    is("nothing held: 10 presses a second", run(60, LR_A), 10); is("B stays alone", run(60, LR_B), 0);
    A = 1; is("held: the same", run(60, LR_A), 10); is("pressed although it repeats", (int)ra_turbo_pressed(), 1 << LR_A); A = 0;
    ra_in_stopped(); is("goes on after a pause", run(60, LR_A), 10);
    is("the speed is normal", ra_turbo_speed(), RA_TB_NORMAL);
    ra_turbo_speed_set(RA_TB_SLOW); is("slow: 6 a second", run(60, LR_A), 6); is("slow", ra_turbo_speed(), RA_TB_SLOW);
    ra_turbo_speed_set(RA_TB_FAST); run(1, LR_A) /* a press that begins with the count is not counted */; is("fast: 15 a second", run(60, LR_A), 15); is("fast", ra_turbo_speed(), RA_TB_FAST);
    ra_turbo_speed_set(7); is("nonsense in the file is normal", ra_turbo_speed(), RA_TB_NORMAL); ra_turbo_speed_set(RA_TB_FAST);
    F1 = 1; run(2, LR_A); B = 1; run(2, LR_A); B = 0; F1 = 0; run(2, LR_A); is("B too", (int)ra_turbo_on(), 1 << LR_A | 1 << LR_B);
    F1 = 1; run(2, LR_A); A = 1; run(2, LR_A); F1 = 0; is("A off again: the game gets no A", run(20, LR_A), 0); is("B goes on", (int)ra_turbo_on(), 1 << LR_B); A = 0;
    F1 = 1; run(2, LR_A); F1 = 0; run(2, LR_A); is("the key alone ends it", (int)ra_turbo_on(), 0); is("and says so", ra_turbo_event(), RA_TB_OFF); is("silence", run(60, LR_B), 0);
    F1 = 1; run(2, LR_A); ra_in_stopped(); run(2, LR_A); A = 1; run(2, LR_A); is("the key held through a pause means nothing", (int)ra_turbo_on(), 0); A = F1 = 0; run(2, LR_A);
    F1 = 1; run(2, LR_A); A = 1; run(2, LR_A); A = F1 = 0; ra_in_begin("nes"); is("the next game starts without", (int)ra_turbo_on(), 0); is("and at normal speed", ra_turbo_speed(), RA_TB_NORMAL);
    run(2, LR_A); X = 1; run(5, LR_X); want("X is no hidden turbo on NES", LR_X, 0); F1 = 1; run(2, LR_A); X = 0; run(1, LR_A); X = 1; run(2, LR_A); is("and gets none", (int)ra_turbo_on(), 0); X = F1 = 0;
    ra_in_begin("psx"); run(2, LR_X); X = 1; run(2, LR_X); want("X on PlayStation", LR_X, 1); X = 0;
    run(2, LR_A); ra_in_turbo_key(0); F1 = 1; run(2, LR_A); A = 1; run(2, LR_A); is("switched off in Settings", (int)ra_turbo_on(), 0); A = F1 = 0;
}
#define F2 K[SDL_SCANCODE_F2]
#define L2 K[SDL_SCANCODE_A]   /* in a game with two screens */
#define R2 K[SDL_SCANCODE_S]
static int touch(void) { return ra_duo_pointer(RETRO_DEVICE_ID_POINTER_PRESSED) != 0; }
static int lower(void) { duo_look_t l; for (int i = 0; i < 40; ++i) { ra_in_poll(); ra_duo_step(1 / 60.0); } ra_duo_look(&l); return l.cam > .5f; }
static void f2(void) {   /* two screens: F2 slides and L2 touches; while F2 has another job L2 slides */
    ra_in_turbo_key(1); ra_in_begin("nds"); ra_duo_f2_set(1); ra_duo_begin(1); is("DS starts on the lower screen", lower(), 1);
    F2 = 1; ra_in_poll(); want("the game gets no L2 from F2", LR_L2, 0); F2 = 0; is("F2 tapped: the upper screen", lower(), 0); F2 = 1; ra_in_poll(); F2 = 0; is("and back", lower(), 1);
    F2 = 1; is("F2 held: a look", lower(), 0); F2 = 0; is("let go: back", lower(), 1);
    F2 = 1; ra_in_poll(); ra_in_stopped(); is("F2 held through the menu", lower(), lower()); F2 = 0; lower();
    if (!lower()) { F2 = 1; ra_in_poll(); F2 = 0; } is("on the lower screen", lower(), 1);
    L2 = 1; is("L2: no slide", lower(), 1); is("L2 touches", touch(), 1); want("the game gets no L2", LR_L2, 0); want("and no R2", LR_R2, 0);
    R2 = 1; lower(); L2 = 0; lower(); is("R2 takes over from L2", touch(), 1); R2 = 0; lower(); is("lifts", touch(), 0);
    L2 = 1; ra_in_poll(); ra_in_stopped(); lower(); is("L2 held through the menu: no touch", touch(), 0); L2 = 0; lower(); L2 = 1; lower(); is("pressed again: touches", touch(), 1); L2 = 0; lower();
    ra_in_turbo_key(2); ra_duo_f2_set(0); int was = lower(); F2 = 1; ra_in_poll(); F2 = 0; is("F2 has another job: no slide", lower(), was);
    L2 = 1; ra_in_poll(); L2 = 0; is("then L2 slides", lower(), !was); L2 = 1; lower(); is("and does not touch", touch(), 0); L2 = 0; lower();
    ra_in_turbo_key(1); ra_in_begin("psx"); ra_in_poll(); F2 = 1; ra_in_poll(); want("other consoles: F2 is no L2", LR_L2, 0); F2 = 0;
}
int main(void) {
    A = 1; ra_in_begin("gba"); ra_in_poll(); want("the A that started the game", LR_A, 0);
    A = 0; ra_in_poll(); A = 1; ra_in_poll(); want("a new A", LR_A, 1); A = 0;
    ra_in_stopped(); B = 1; RIGHT = 1; ra_in_stopped();
    for (int i = 0; i < 90; ++i) { ra_in_poll(); want("the B that closed the menu, held on", LR_B, 0); want("a held direction", LR_RIGHT, 1); }
    A = 1; ra_in_poll(); want("A while that B is still held", LR_A, 1); want("B still held", LR_B, 0);
    B = 0; ra_in_poll(); B = 1; ra_in_poll(); want("B pressed again", LR_B, 1);
    ra_in_poll(); want("B held in the game", LR_B, 1);
    turbo(); f2();
    puts(bad ? "FAILED" : "ALL PASSED");
    return bad;
}
