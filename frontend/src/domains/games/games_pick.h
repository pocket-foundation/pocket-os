/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Which game next: the order of the cards of "What to play" (games_suggest.h) and why each is there. Worked out when the
 * page opens, from what is in memory: no file of a game is read. The games are sorted into piles (a kind you play much,
 * left off, a favorite not started, for a change, played before, the rest) and one is taken from each in turn, never two
 * of a system or kind in a row while there is a choice. Left out: finished, not startable, played in the last two weeks.
 * What was shown comes last until all were shown, also after a restart (<SD1>/.pocketos/suggested.txt). */
#include "domains/games/games_wall.h"

typedef enum { PICK_LEFT = 0, PICK_FAV, PICK_KIND, PICK_CHANGE, PICK_AGAIN, PICK_REST, PICK_PILES } pick_pile_t;
typedef enum { WHY_LEFT = 0, WHY_FAV, WHY_KIND, WHY_CHANGE, WHY_AGAIN, WHY_NEW, WHY_OLDEST, WHY_ONLY, WHY_TWO, WHY_RANDOM, WHY_NOW } pick_why_t;
typedef struct {
    wall_ref_t    ref;     /* con -1: the last card, "that's all of them" */
    unsigned      key;     /* the game, whatever its place in the library */
    unsigned char pile, why, genre, spot;   /* spot: it was saved, A goes on there */
} pick_t;

/* con: one system, -1 = all. late: keys that stay out of the first five (n_late). Returns the count and *out (free it). */
int  games_pick_deal(int con, unsigned seed, const unsigned *late, int n_late, pick_t **out);
int  games_pick_any(int con);                   /* that system has a game to suggest */
unsigned games_pick_key(const game_rom_t *rom);
void games_pick_why(const pick_t *p, char *out, size_t cap);     /* "You left off in May, after 3 h" */
void games_pick_line(const pick_t *p, char *out, size_t cap);    /* "Puzzle · 2003", without what the reason says already */
void games_pick_seen(unsigned key);
void games_pick_forget(void);                   /* shuffled: all are new again */
void games_pick_save(void);
