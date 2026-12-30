/* SPDX-License-Identifier: AGPL-3.0-only */
/* The turbo key and the buttons that press themselves (retroarch_turbo.h). No SDL, no settings: scripts/test-input.sh. */
#include "domains/games/retroarch_turbo.h"

/* Game frames down, and as many up: 6, 10 and 15 presses a second. Three are also seen by games that look at the buttons
 * 30 or 20 times a second; two are not always. */
static const unsigned HALF[RA_TB_SPEEDS] = {5, 3, 2};
#define ASK  12  /* the key held this long: say what comes next */

static unsigned g_can, g_on, g_pressed, g_frame, g_half = 3;
static unsigned g_was;       /* buttons down in the poll before */
static unsigned g_eat;       /* pressed together with the key: the game sees them after they were let go */
static int g_key, g_armed, g_used, g_event;   /* armed: the key went down while the game ran */
static unsigned g_key_at;

void ra_turbo_begin(unsigned can) { g_can = can; g_on = g_pressed = g_eat = 0; g_key = 1; g_armed = g_used = 0; g_event = RA_TB_NONE; ra_turbo_speed_set(RA_TB_NORMAL); }
void ra_turbo_stopped(void) { g_key = 1; g_armed = 0; g_pressed = 0; }
void ra_turbo_tick(void) { ++g_frame; }
unsigned ra_turbo_can(void) { return g_can; }
unsigned ra_turbo_on(void) { return g_on; }
void ra_turbo_set(unsigned mask) { g_on = mask & g_can; }
void ra_turbo_speed_set(int s) { g_half = HALF[s >= 0 && s < RA_TB_SPEEDS ? s : RA_TB_NORMAL]; }
int ra_turbo_speed(void) { int s = 0; while (HALF[s] != g_half) ++s; return s; }
unsigned ra_turbo_pressed(void) { return g_pressed; }
int ra_turbo_event(void) { int e = g_event; g_event = RA_TB_NONE; return e; }

void ra_turbo_pad(int16_t *pad, int key) {
    unsigned down = 0;
    for (int i = 0; i < 16; ++i) if (pad[i]) down |= 1u << i;
    if (key && !g_key) { g_armed = 1; g_used = 0; g_key_at = g_frame; }
    if (g_armed && key) {
        unsigned hit = down & ~g_was & g_can;   /* a button that was down before the key does not count */
        if (hit) { g_on ^= hit; g_eat |= hit; g_used = 1; g_event = g_on ? RA_TB_CHANGED : RA_TB_OFF; }
        else if (!g_used && g_frame - g_key_at == ASK) g_event = RA_TB_ASK;
    }
    if (g_armed && !key) {
        g_armed = 0;
        if (!g_used) { g_event = g_on ? RA_TB_OFF : RA_TB_HOWTO; g_on = 0; }
    }
    g_key = key;
    g_was = down;
    g_eat &= down;
    g_pressed = down & g_on & ~g_eat;
    for (int i = 0; i < 16; ++i) {
        if (g_on >> i & 1u) pad[i] = g_frame % (2 * g_half) < g_half;
        else if (g_eat >> i & 1u) pad[i] = 0;
    }
}
