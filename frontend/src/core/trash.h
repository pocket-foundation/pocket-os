/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The trash of a card, <card>/.pocketos/trash/, shared by Files and Photos: move in, list, put back, delete for good,
 * and the 30-day rule. An item is renamed to <trash>/<id>/<name> (instant for any size) and gets one line in
 * <trash>/index.tsv: "id \t deleted (epoch) \t original folder \t name".
 * The 30-day rule (trash_check) never trusts the clock alone, it can be unset or wrong: nothing expires while it is not
 * set, an item deleted without a date starts its 30 days when the date is known, and what is too old goes only when a
 * second look, a day or more after the first, still finds it too old.
 * Main thread only, except the removing itself. Snapshot mode writes nothing (POCKETOS_SNAPSHOT_STATES=1 allows it). */
#include <stddef.h>
#include <time.h>

#define TRASH_DAYS 30
#define TRASH_PATH 1024
#define TRASH_NAME 256

typedef struct { char id[32]; time_t when; char orig[TRASH_PATH]; char name[TRASH_NAME]; int is_dir; } trash_item_t;

const char *trash_card(int i);                  /* 0 = SD1, 1 = SD2, whether it is there or not */
void trash_dir(const char *card, char *out, size_t cap);
/* Index entries still held, oldest first; *out malloc'd (caller frees). */
int  trash_load(const char *card, trash_item_t **out);
int  trash_count(const char *card);
void trash_save(const char *card, const trash_item_t *v, int n);
/* dir/name can go to card's trash (on the card, not the trash or .pocketos itself). */
int  trash_usable(const char *card, const char *dir, const char *name);
int  trash_move(const char *card, const char *dir, const char *name);   /* 0 = moved; trash_sync() after the last one */
void trash_sync(const char *card);              /* the list reaches the card before a power cut can lose it */
/* Back to its folder (made again if gone); *as = the name it got ("x (2).txt" when taken). */
int  trash_restore(const char *card, const trash_item_t *it, char *as, size_t cap);
/* For good: 0 = out of the trash at once, the space comes back after trash_purge() (a thread of its own). */
int  trash_drop(const char *card, const trash_item_t *it);
void trash_purge(void);
/* The 30-day rule on both cards; when the UI starts, Photos opens, Files lists the cards. Reads one small file per card. */
void trash_check(void);
int  trash_days_left(time_t when);              /* 0 = goes next; -1 = not known (the clock is not set) */
