/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* On-disk thumbnail cache (worker thread only):
 *   <POCKET_FILES_ROOT or /mnt/SD1>/.pocketos/thumbs/<key>.raw
 *   key  = FNV-1a 64 of (path, size, mtime, thumb w, thumb h), 16 hex digits
 *   file = "PTH1", u16 w, u16 h (little-endian), then w*h ARGB8888 words;
 *          w = h = 0 marks a picture that could not be decoded (no retry).
 * Written via <file>.tmp + rename. Snapshot mode neither reads nor writes. */
#include <stdint.h>

/* 1 = found: *px is a malloc'd tw x th thumb, or NULL for the "bad" marker. */
int  phc_load(const char *path, int tw, int th, uint32_t **px);
void phc_save(const char *path, int tw, int th, const uint32_t *px);  /* px NULL: bad marker */
