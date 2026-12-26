/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The save states app's list: every save state on the card, by game, with its
 * size and time. Read when the app opens and never in the background; reading
 * and deleting run on one worker thread (core/job1.h). File names: games_state.h. */
#include <time.h>
#include "domains/games/games_library.h"

typedef struct {
    int       slot;     /* GST_* / 1..5 / GST_QUICK + N */
    long long bytes;    /* its picture included */
    time_t    at;
} save_file_t;

typedef struct {
    char        *folder;   /* system folder, "" = the old flat states/ folder */
    char        *stem;     /* the game's file name without its extension */
    save_file_t *f;        /* newest first */
    int          n, con;   /* con: -1 = a system we don't know */
    long long    bytes;
    time_t       last;     /* newest save, or last played when that is later */
    char         title[96];
    const game_rom_t *rom; /* NULL = not on the card (any more); good until the library is read again */
} save_game_t;

typedef struct {
    save_game_t *v;        /* in the order asked for */
    int          n, saves;
    long long    bytes, free_bytes;
} save_set_t;

void              saves_read(void);               /* start reading the card (again) */
/* Every frame: takes what the worker finished. 1 = the list changed. *gone / *freed: a delete ended, -1 = none. */
int               saves_poll(int *gone, long long *freed);
int               saves_relink(void);             /* every frame: 1 = the library was read again, the games were matched anew */
const save_set_t *saves_set(void);
int               saves_ready(void);              /* the first read is done */
int               saves_busy(void);               /* reading or deleting */
void              saves_sort(int by_last);        /* 0 biggest first, 1 last played first */
/* Delete n saves of one game (their slots). 0 = started. */
int               saves_delete(const save_game_t *g, const int *slots, int n);
void              saves_path(const save_game_t *g, int slot, char *out, size_t cap);
void              saves_forget(void);             /* the app is opened: start with an empty list */
