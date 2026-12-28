/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What the site is asked for the offline achievements (achv_off.h). It is never told that a game is played, and
 * never asked about a file it does not know. The job's thread only; every call waits for the network. */
#include <stdint.h>

enum { AOA_OK = 0, AOA_NONE, AOA_NET, AOA_KEY, AOA_CARD };   /* NONE: it has none for this; NET: no answer; KEY: sign in again; CARD: can't write */

int  aoa_system(uint32_t console);         /* all fingerprints it knows, and how far the player is; kept for the next calls */
uint32_t aoa_game(const char *hash);       /* its number for a fingerprint, 0 = unknown or without achievements */
int  aoa_get(const char *hash, uint32_t game);   /* the achievements and what is unlocked, onto the card */
void aoa_free(void);
extern void (*aoa_wait)(int ms);           /* between two requests */
