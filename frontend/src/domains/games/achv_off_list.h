/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What is known about each game file for the offline achievements: its fingerprint and whether the card has its
 * achievements. <SD1>/.pocketos/achievements/offline/games.tsv, without names. The job's thread only. */
#include <stdint.h>

/* n: no fingerprint, u: the site has no achievements for it, e: the same, found out by asking, h: not here yet, r: ready */
typedef struct { uint64_t key; uint32_t size, mtime, game; char hash[33], st; } aol_t;

void   aol_load(const char *user);              /* of another player: the fingerprints stay, nothing is ready */
void   aol_save(void);                          /* when something changed */
void   aol_free(void);
aol_t *aol_find(uint64_t key);                  /* NULL = never looked at; valid until aol_add() */
aol_t *aol_add(uint64_t key);                   /* the same, made when missing; NULL = no memory */
void   aol_touch(void);
uint64_t aol_key(const char *folder, const char *path);
