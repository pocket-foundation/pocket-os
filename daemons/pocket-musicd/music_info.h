/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* INFO reply: the current song's tags and stream facts for the UI's info
 * sheet (docs/ux/01-media-apps.md §2.2.3). Read once per request from the
 * file's headers (mtag_read, bounded), nothing kept. */

#include <stddef.h>

/* "INFO\n" then one "key=value\n" line per known field: path, size (bytes),
 * title, artist, album, albumartist, genre, track, disc, year, dur (s),
 * codec, rate (Hz), bits, ch, kbps, kbps_avg (1 = worked out from size and
 * duration), rg_track / rg_album (1/100 dB), rg_tpeak / rg_apeak (1/100000).
 * Returns the length written (truncated to cap - 1). */
size_t minfo_format(const char *path, char *out, size_t cap);
