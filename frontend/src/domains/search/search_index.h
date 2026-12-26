/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* On-demand name index for universal search (REQ §13.1, §13.4).
 *
 * Nothing runs in the background: when Search opens, a worker checks each
 * disk source (games, videos, books, photos, files) against a cheap stamp
 * (root paths + the mtimes of the top two folder levels + gamelist.xml) and
 * rebuilds only the stale ones. One text file per source in
 * <files root>/.pocketos/search/<source>.idx:
 *
 *   #psi1 <source> <stamp hex> <entries>
 *   <folded key> \t <display name> \t <sub line> \t <absolute path>
 *
 * The folded key is lower-case, diacritics stripped, '_' as a space, so a
 * query scans it with strstr and no per-entry folding. A query streams the
 * file line by line and keeps only the best SI_TOP hits per source (bounded
 * RAM whatever the library size). Music comes from pocket-musicd's list
 * (already in RAM), not from a file; settings
 * come from core/set_index.h. Pure C + POSIX (no SDL), so it can be
 * benchmarked on its own. */

#include <stddef.h>
#include <stdint.h>

typedef enum { SK_GAME = 0, SK_MUSIC, SK_VIDEO, SK_BOOK, SK_PHOTO, SK_FILE, SK_SETTING, SK_COUNT } sk_kind_t;

#define SI_TOP       40    /* hits kept per source */
#define SI_NAME      96
#define SI_SUB       64
#define SI_PATH      400
#define SI_QUERY     64

typedef struct {
    int  kind;          /* sk_kind_t */
    int  score;
    int  ref;           /* music: library index; settings: row id (core/set_index.h) */
    char name[SI_NAME];
    char sub[SI_SUB];
    char path[SI_PATH];
} si_hit_t;

typedef struct {
    si_hit_t hits[SI_TOP];   /* best first */
    int      n;              /* kept */
    int      total;          /* all matches */
} si_top_t;

/* ---- search_index.c ---- */
/* Lower-case, strip Latin diacritics (é -> e, ß -> ss), '_' -> ' '. Returns length. */
size_t si_fold(const char *in, char *out, size_t cap);
/* 0 = no match, 1 = substring, 2 = starts a word, 3 = prefix of the key. */
int    si_rank(const char *folded_key, const char *folded_q);
/* Score of a match: rank first, then a boost for recent items, then shorter names. */
int    si_score(int rank, int boosted, size_t name_len);
void   si_top_add(si_top_t *t, const si_hit_t *h);
/* Directory of the index files (created on demand); "" when none can be used. */
const char *si_dir(void);
int    si_fresh(int kind);           /* index exists and its stamp is current */
int    si_build(int kind);           /* rewrite the index: entries, -1 on error */
/* Streams kind's index into top. boost: FNV-1a hashes of recent paths (sorted). */
int    si_scan(int kind, const char *folded_q, const uint32_t *boost, int nboost, si_top_t *top);
uint32_t si_hash(const char *s);

/* ---- search_src.c: what each source contains ---- */
typedef void (*si_emit_fn)(void *u, const char *key_extra, const char *name, const char *sub, const char *path);
int      si_src_roots(int kind, char roots[][SI_PATH], int max);   /* existing, distinct roots */
void     si_src_walk(int kind, const char *root, si_emit_fn emit, void *u);
uint64_t si_src_stamp(int kind);
const char *si_kind_name(int kind);   /* "games", "music", ... (file names, labels) */
/* search_meta.c: the reader's cached title / author of a book (1 = found). */
int      si_book_meta(const char *path, char *title, size_t tcap, char *author, size_t acap);
/* A book row like the shelf's: disp in = file stem, out = title (extra = the
 * stem, so the file name still matches); sub = author, "comic", "pdf document". */
void     si_book_row(const char *path, char *disp, size_t dc, char *extra, size_t ec, char *sub, size_t sc);
uint64_t si_book_meta_stamp(void);
