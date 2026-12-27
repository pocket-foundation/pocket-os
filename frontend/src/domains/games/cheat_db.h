/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Built-in cheat database (libretro-database cht/, CC BY-SA 4.0), packed by
 * scripts/pack-cheats.py into /usr/share/pocketos/cheats/<sys>.pak + <sys>.idx
 * (POCKETOS_CHEATS_DIR overrides the folder for desktop tests). The same pair of
 * files in the user's folder on the card is used instead (psp: only there).
 *   .idx: sorted lines "key \t name \t offset \t packed \t raw \t cheats"
 *   .pak: one zlib stream per file, back to back
 * Lookups binary-search the .idx on disk (a few small reads); nothing is
 * unpacked to disk. docs/ux/cheats.md §8.2. */

#include <stddef.h>

#define CDB_NAME 160

typedef struct {
    char name[CDB_NAME];   /* file name without .cht, user case */
    long off, plen, rlen;
    int  count;            /* cheats with a code */
    int  close;            /* word-overlap result, not a key hit */
    int  score;            /* fuzzy: Jaccard x 1000 */
} cdb_row_t;

/* Title key: must stay identical to norm_key() in scripts/pack-cheats.py. */
void  cheat_norm_key(const char *name, char *out, size_t cap);
/* Pak system name for a console tag ("SNES" -> "snes", "GEN" -> "megadrive");
 * "" when the system has no cheat list (arcade, ports, unknown). */
const char *cheat_sys_for_tag(const char *tag);
const char *cheat_db_dir(void);
void  cheat_db_set_user_dir(const char *dir);   /* <base>/.pocketos/cheats/db */
int   cheat_db_on_card(const char *sys);       /* the list in use is the user's own */
int   cheat_db_has(const char *sys);           /* the .idx exists */
/* Rows whose key equals `key` (in .idx order); returns the count. */
int   cheat_db_lookup(const char *sys, const char *key, cdb_row_t *rows, int max);
/* The best row for this ROM among n key hits (docs/ux/cheats.md §8.2):
 * exact stem, then no code-format tag, then the ROM's region, then
 * USA > World > Europe > Japan, then the most cheats. -1 when n == 0. */
int   cheat_db_best(const char *rom_stem, const cdb_row_t *rows, int n);
/* 1 = the names are the same, or name the same region. */
int   cheat_db_same_release(const char *rom_stem, const char *name);
/* Word-overlap candidates (Jaccard >= 0.5), best first; reads the whole .idx. */
int   cheat_db_fuzzy(const char *sys, const char *key, cdb_row_t *rows, int max);
/* Live search for the picker: every query word must start a key word.
 * The .idx stays in memory until cheat_db_search_end(). */
int   cheat_db_search(const char *sys, const char *query, cdb_row_t *rows, int max);
void  cheat_db_search_end(void);
/* Inflate the named file (malloc'd, NUL-terminated). NULL when missing. */
char *cheat_db_read(const char *sys, const char *name, size_t *len);
