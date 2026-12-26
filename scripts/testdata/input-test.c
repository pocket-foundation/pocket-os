/* SPDX-License-Identifier: AGPL-3.0-only */
/* The cases of scripts/test-input.sh. */
#include "domains/games/retroarch_input.h"
#include "domains/games/retroarch_abi.h"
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
int main(void) {
    A = 1; ra_in_begin("gba"); ra_in_poll(); want("the A that started the game", LR_A, 0);
    A = 0; ra_in_poll(); A = 1; ra_in_poll(); want("a new A", LR_A, 1); A = 0;
    ra_in_stopped(); B = 1; RIGHT = 1; ra_in_stopped();
    for (int i = 0; i < 90; ++i) { ra_in_poll(); want("the B that closed the menu, held on", LR_B, 0); want("a held direction", LR_RIGHT, 1); }
    A = 1; ra_in_poll(); want("A while that B is still held", LR_A, 1); want("B still held", LR_B, 0);
    B = 0; ra_in_poll(); B = 1; ra_in_poll(); want("B pressed again", LR_B, 1);
    ra_in_poll(); want("B held in the game", LR_B, 1);
    puts(bad ? "FAILED" : "ALL PASSED");
    return bad;
}
