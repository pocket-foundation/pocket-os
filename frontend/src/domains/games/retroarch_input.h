/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Controller input for the libretro host (retroarch.c): keyboard (desktop),
 * the PocketOS-Gamepad's buttons, D-pad hat and sticks -> port 0.
 * The sticks reach the core as RETRO_DEVICE_ANALOG. A game without analog
 * input also gets the left stick as the D-pad ("stick mirrors the D-pad"):
 * on for a system that never had a stick (con tag list in retroarch_input.c),
 * and for any other core until it reads the left stick itself (a PS1 game in
 * analog mode, an analog arcade game): from then on the stick is its own. */
#include <stdint.h>

void    ra_in_begin(const char *system);   /* its folder name ("psx"), never the label ("PSX"); retroarch_start, before the core runs */
/* The game stands still: a button that is down when it goes on (A or B that closed the menu, loaded a state, chose a
 * moment) belongs to the menu, and the game sees it only after it was let go. Not the D-pad and sticks: a direction
 * may be held on purpose. The same when a game starts. */
void    ra_in_stopped(void);
void    ra_in_turbo_key(int f);             /* 1 = F1, 2 = F2, 0 = no turbo */
void    ra_in_poll(void);                   /* retro_input_poll */
int16_t ra_in_state(unsigned port, unsigned dev, unsigned idx, unsigned id);   /* retro_input_state */
void    ra_in_plug(void *dl, const char *core_so);   /* after load_game: which pad is plugged in */
