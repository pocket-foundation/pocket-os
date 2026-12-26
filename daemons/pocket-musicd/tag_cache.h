/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* On-disk tag cache for the library scan: <conf dir>/music_tags.cache, one
 * text line per scanned file keyed by path + size + mtime, so a rescan of an
 * unchanged library opens no audio file. Only alive during a scan (the index
 * and the next file's text are freed by tagc_end); rewritten only when a file
 * was parsed or the set of files changed. Line format (tab-separated, the
 * path last so it may hold anything but a newline):
 *   size  mtime  dur  track  disc  year  rg_flags  rg_track_cdb  rg_album_cdb
 *   rg_track_pk  rg_album_pk  title  artist  album  albumartist  path
 * (magic "pocket-musictags 2"; a v1 cache is ignored and rewritten). */

#include "music_tags.h"

#include <stdint.h>

void tagc_begin(void);
/* 1 and *out filled when path has an entry with this size and mtime. */
int  tagc_lookup(const char *path, int64_t size, int64_t mtime, mtag_t *out);
/* Records path for the next cache file; parsed = 1 when it was not a hit. */
void tagc_put(const char *path, int64_t size, int64_t mtime, const mtag_t *t, int parsed);
/* Writes the cache if anything changed, frees everything; returns hits. */
int  tagc_end(void);
