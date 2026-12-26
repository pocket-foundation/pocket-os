/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* CPU clock floor while a game plays. The governor clocks down in the idle part of each
 * frame and a game that fits at 2 GHz is then late at 1.2 GHz. The floor starts at the
 * middle, goes up a step when a turn is late or nearly so, and down after seconds with a
 * lot of room, so a Game Boy game does not hold a high clock. */

/* Before each turn, and before the core is loaded: the calling thread, and the threads the core
 * starts from it, go ahead of everything but the sound. heavy: from the highest clock down. */
void games_clock_play(int heavy);
/* One turn of the game: busy = work / vblank time, late = it missed one. */
void games_clock_turn(double busy, int late);
/* Not playing: the profile alone decides again. After a pause the game goes on where the floor was. */
void games_clock_release(int pause);
