/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* An even beat for heavy games on the gpu that draw every second or third frame (N64, PSP;
 * retroarch_tick; pure, no clock or device).
 *
 * Such a game has one heavy frame and then empty ones. The heavy one misses its vblank, so
 * with one frame a turn its pictures stay on the screen for 2, 3, 1, 2 ... vblanks: full speed
 * by the clock, and still not smooth. Here one turn runs the empty frames and the picture
 * after them together, and a turn starts every 2nd (3rd) vblank: every picture stays equally long.
 * A short stumble (Saturn: two pictures in a row when the player is hit) does not end the beat, and costs no time. */

typedef struct {
    int    gap, since, same;   /* frames from picture to picture; since the last one; pictures in a row with this gap */
    int    on, credit;         /* the beat is kept; frames due by the clock and not run yet */
    int    miss;               /* pictures in a row that came too early or late while it was kept */
    double pic_us;             /* running cost of a frame with a picture */
} ra_even_t;

void ra_even_reset(ra_even_t *e);
void ra_even_ran(ra_even_t *e, int pic, double us, double period_us);   /* after every frame of the core */
/* due: frames due by the clock since the last call. 0 = not such a game now, -1 = not yet,
 * else run this many frames and show the newest picture of them: one more than the screen has time for would cost speed. */
int  ra_even_turn(ra_even_t *e, int due);
/* How many vblanks each picture should stay (vblank_beat()), light games too; 0 = every one is new, or no steady gap. */
int  ra_even_stay(const ra_even_t *e);
