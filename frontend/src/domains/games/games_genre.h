/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The kinds of games: whatever words a gamelist uses for the genre, sorted into eleven groups, each with its words and
 * its symbol. Used by "What to play" (games_suggest.h). */
#include <SDL.h>
#include "domains/games/games_library.h"

enum { GENRE_RPG = 0, GENRE_PLATFORM, GENRE_ACTION, GENRE_STRATEGY, GENRE_PUZZLE, GENRE_SHOOTER, GENRE_FIGHTING, GENRE_RACING,
       GENRE_SPORTS, GENRE_SIMULATION, GENRE_CASUAL, GENRE_COUNT, GENRE_NONE = GENRE_COUNT };

int         games_genre_of(const game_rom_t *rom);   /* GENRE_NONE: not known, or no word we sort */
const char *games_genre_many(int g);                 /* "racing games" */
const char *games_genre_one(int g);                  /* "a racing game" */
void        games_genre_symbol(SDL_Renderer *r, int g, int px, int x, int y, SDL_Color c);
void        games_genre_shutdown(void);              /* before the renderer goes */
