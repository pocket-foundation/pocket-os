/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Multi-disc references (docs/rom-layout.md, "Multi-disc games"): the files an
 * .m3u playlist or a .cue sheet points at, as normalised absolute paths. The
 * games library (games_rules.c) and the search index (search_src.c) both use
 * them to hide discs that a playlist already stands for.
 *
 * Normalising: UTF-8 BOM, CRLF, leading / trailing blanks, "#" comments, a
 * "|label" suffix (RetroArch m3u), Windows backslashes, "./", "../" and "//"
 * segments; relative entries resolve against the playlist's folder, absolute
 * ones stay. Matching is ASCII case-insensitive, like the exFAT card. */
#include <stddef.h>

typedef void (*disc_ref_fn)(const char *abs_path, void *ud);

/* Backslashes to "/", then "//", "/./" and "/x/../" collapsed, in place. */
void     disc_path_norm(char *p);
/* dir-of(file) + "/" + rel (or rel when absolute), normalised. 0 = ok, -1 = too long. */
int      disc_ref_join(const char *file, const char *rel, char *out, size_t cap);
/* Calls fn for each entry; returns the number of entries (-1 = unreadable). */
int      disc_m3u_each(const char *m3u, disc_ref_fn fn, void *ud);
/* Calls fn for each FILE "..." line of a cue sheet; returns the count (-1 = unreadable). */
int      disc_cue_each(const char *cue, disc_ref_fn fn, void *ud);
/* FNV-1a over the ASCII-lower-cased path. */
unsigned disc_path_hash(const char *p);

/* A set of paths, ASCII case-insensitive. Zero-initialise; free with disc_set_free. */
typedef struct { char **t; size_t cap, n; } disc_set_t;
void disc_set_add(disc_set_t *s, const char *path);
int  disc_set_has(const disc_set_t *s, const char *path);
void disc_set_free(disc_set_t *s);
