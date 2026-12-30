/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Turbo, the part that touches the game's buttons (retroarch_input.c asks here in every poll). Hold the turbo key and
 * press a button: from then on the button presses itself, as fast as the speed says. The same again, or the key alone,
 * ends it. The key alone never starts it. What the player sees of it is games_turbo.c. */
#include <stdint.h>

enum { RA_TB_NONE = 0, RA_TB_CHANGED, RA_TB_OFF, RA_TB_ASK, RA_TB_HOWTO };
enum { RA_TB_SLOW = 0, RA_TB_NORMAL, RA_TB_FAST, RA_TB_SPEEDS };

void     ra_turbo_begin(unsigned can);   /* a game starts (or ended): nothing repeats, speed normal; can = the buttons this console has */
void     ra_turbo_stopped(void);         /* the game stands still: a held turbo key means nothing any more */
void     ra_turbo_tick(void);            /* once per game frame */
void     ra_turbo_pad(int16_t *pad, int key);   /* the buttons as pressed -> as the game sees them */
unsigned ra_turbo_can(void);
unsigned ra_turbo_on(void);              /* the buttons that repeat (1 << LR_A ...) */
void     ra_turbo_set(unsigned mask);
void     ra_turbo_speed_set(int speed);  /* anything else than RA_TB_SLOW .. FAST = normal */
int      ra_turbo_speed(void);
unsigned ra_turbo_pressed(void);         /* of those, the ones the player holds down */
int      ra_turbo_event(void);           /* what to tell the player since the last call, RA_TB_* */
