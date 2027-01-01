/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What the page About this game shows in the new look (games_dots_about.c); games_about.c fills it when it opens. */
#include "domains/games/games_dots.h"

typedef struct { const char *label; char value[384]; } about_row_t;
typedef struct {
    const game_rom_t *rom;        /* NULL: the game is gone from the card */
    const char *title, *time;     /* "3 h 20 min" */
    int con, plays;
    const about_row_t *row;       /* the first `nrec` are its play record */
    int n, nrec, top;             /* top: the first of the others that shows */
    int got, of;                  /* achievements; of = 0: none */
    int month[12];                /* minutes, the last one is this month */
    int last_month;               /* 0..11, -1: the clock is not set */
} about_t;
void gd_about_months(about_t *a, const char *folder, const char *rel);
int  gd_about_render(const dk_t *k, const about_t *a);   /* returns how many rows are left under the last one */
