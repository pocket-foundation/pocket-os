/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What the device knows about one game, in words: why it cannot start, when it
 * was saved or played, genre and year, saves, discs. Shared by the console
 * panel, modern's info strip, the rows and "about this game". */
#include "domains/games/games_library.h"

typedef struct {
    const char *block;     /* why it cannot start ("needs a bios"), NULL = it can */
    char  sticker[48];     /* block, else "saved 2 h ago" ("saved" without a clock), else "" */
    char  meta[96];        /* "puzzle · 2003" */
    char  released[8];     /* "2003", "" = not known */
    char  players[24];     /* "1–4" */
    char  time[24];        /* play time "3 h 20 min", "" = under a minute or not counted */
    char  played[32];      /* last played "today", "12 dec"; "" = never, or the clock is not set */
    char  first[32];       /* the same for the first time */
    char  finished[32];    /* "26 dec"; "" = not finished, or no date (rom->finished says which) */
    char  line[72];        /* "3 h 20 min · last played 12 dec", as far as known */
    char  achv[24];        /* "12 of 40" achievements; "" = none, or not played with an account */
    int   plays;
    int   was_played, saved, slots;
    int   discs, needs_files;   /* read from the card: 0 until the focus rests */
} game_facts_t;

/* Facts of the focused game; rest = the focus stands still, so files may be read. */
const game_facts_t *games_facts(const game_rom_t *rom, int rest);
/* Why a game cannot start as it is ("no emulator", "needs a bios", "bios
 * doesn't match", "needs gpu"), else NULL. */
const char *games_block(const game_rom_t *rom);
const char *games_sys_block(int con);
/* 1 when there is a spot to go back to: an auto save, resume games not off,
 * nothing in the way. A continues there straight away only with quick resume. */
int  games_has_spot(const game_rom_t *rom);
int  games_will_continue(const game_rom_t *rom);
/* "saved 2 h ago" / "played 5 d ago" / "" for a row. */
void games_when_text(const game_rom_t *rom, char *out, size_t cap);
/* 1 once `key` has stayed the same for 140 ms (keeps frames coming until then). */
int  games_rest(Uint32 key);
