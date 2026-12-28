/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What is known about the achievements of a game, kept on the card so its details and its list work
 * without Wi-Fi: <SD1>/.pocketos/achievements/games/<id>.tsv, written when the game was played. Pictures
 * lie with the other caches: <SD1>/.pocketos/thumbs/achievements/. */
#include "domains/games/games_library.h"
#include <stddef.h>

typedef struct {
    unsigned  id;
    int       points;
    long long at;                 /* unlocked then, 1 = unlocked, day unknown, 0 = locked */
    char      badge[12];
    char      title[96], text[200];
} achv_item_t;
typedef struct { int got, all, n; achv_item_t *v; } achv_set_t;   /* v: unlocked first, newest on top */

void achv_key(const char *folder, const char *rom_path, char *out, size_t cap);   /* the game's file name there */
int  achv_data_save(const char *key, const char *user, const achv_set_t *s);
/* The numbers only (v NULL), or the whole list. 0 = nothing known, or somebody else's. */
int  achv_data_count(const char *key, int *got, int *all);
int  achv_data_load(const char *key, achv_set_t *s);
void achv_data_free(achv_set_t *s);
void achv_data_order(achv_set_t *s);
const char *achv_pic_path(const char *badge, char *out, size_t cap);
