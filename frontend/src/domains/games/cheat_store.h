/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <stdbool.h>
/* Cheats of the running game (docs/ux/cheats.md §8): one list built from
 *   1. a user .cht on the SD card (<base>/cheats/<sys>/<stem>.cht ... chain), else
 *      the built-in libretro file matched by title (cheat_db.c), and
 *   2. the user's own codes, always appended:
 *      <base>/.pocketos/cheats/<sys>/<stem>.mine.cht (RetroArch .cht format).
 * Choices live in <base>/.pocketos/cheats/<sys>/<stem>.state (source=, start=,
 * ask=, on=code|desc), written when the cheats screen closes and at quit, never
 * per toggle, never in snapshot mode. Global toggles: .pocketos/cheats/cheats.conf.
 * Nothing is read until the drawer first asks (cheat_store_ensure), except the
 * state file at game start (start=1 applies the remembered list). */

#include <stddef.h>
#include "domains/games/cheat_db.h"

#define CS_MAX   1024   /* entries kept; longer files show "showing 1024 of N" */
#define CS_DESC  128
#define CS_TYPED 128    /* longest code the own-code form can edit; codes from files have no limit */
#define CS_CANDS 8

enum { CS_CHEAT = 0, CS_SECTION = 1 };
enum { CS_FROM_DB = 0, CS_FROM_SD, CS_FROM_MINE };
enum { CSO_START = 0, CSO_ASK, CSO_WARN, CSO_CODES };   /* per game: start, ask; global: warn, codes */

typedef struct {
    char desc[CS_DESC];
    char *code;             /* heap, never NULL in the list */
    unsigned char kind, from, on;
} cs_entry_t;

/* Session (retroarch.c): begin after the core loaded the game, end before unload. */
void  cheat_store_begin(const char *base, const char *tag, const char *stem, const char *path, int supported);
void  cheat_store_end(void);
void  cheat_store_played(void);          /* every frame of play: a start with cheats went well after ten seconds */
void  cheat_store_ensure(void);          /* lazy load + match, once per session */
const char *cheat_store_take_start_msg(void);   /* "2 cheats on from last time" once, else NULL */

int   cheat_store_supported(void);       /* the core has retro_cheat_set */
const char *cheat_store_sys(void);       /* pak system ("snes"), "" for arcade / unknown */
const char *cheat_store_stem(void);
int   cheat_store_count(void);           /* entries incl. section labels */
cs_entry_t *cheat_store_get(int i);
int   cheat_store_on_count(void);
int   cheat_store_mine_count(void);
int   cheat_store_file_count(void);      /* cheats from the file (not mine) */
int   cheat_store_total(void);           /* entries in the file before the cap */
void  cheat_store_set_on(int i, int on);
void  cheat_store_all_off(void);
/* Drawer value per §2.1; returns 1 when it is an "N on" count (accent_ink). */
int   cheat_store_value(char *out, size_t cap);

/* File in use: "Super Mario World (USA)", "sd card" or "none". */
const char *cheat_store_file_label(void);
int   cheat_store_from_sd(void);
int   cheat_store_db_on_card(void);                /* the matched list is from <SD>/.pocketos/cheats/db */
const char *cheat_store_other_region(void);   /* "American", ...: the game's own version when all candidates are for another one, else NULL */
int   cheat_store_cands(const cdb_row_t **rows);   /* picker candidates (key hits or close matches) */
void  cheat_store_pick(const char *name);          /* NULL = no cheat file; keeps the on-list by code */

int   cheat_store_opt(int which);
void  cheat_store_set_opt(int which, int v);

/* Own codes; return the entry index or -1. Writes the .mine.cht at once. */
int   cheat_store_add_mine(const char *desc, const char *code, int on);
int   cheat_store_edit_mine(int i, const char *desc, const char *code);   /* code NULL: stays */
int   cheat_store_delete_mine(int i);
void  cheat_store_save_state(void);      /* only when something changed */
void cheat_store_give(void (*set)(unsigned, bool, const char *));   /* every cheat that is on, in list order, to the core */
