/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <stddef.h>

/* Multi-disc playlists for the libretro host (docs/rom-layout.md, "Multi-disc
 * games"). Cores read an .m3u in their own, stricter way (PCSX ReARMed glues
 * every line onto the playlist's folder, keeps a BOM, a "|label" or a trailing
 * blank in the name, and knows no backslashes or absolute paths). When a
 * playlist would trip a core, the host hands it a clean copy with the same
 * file name: every entry normalised (core/disc_refs.h), case-corrected against
 * the folder, and written relative to the copy's folder. */

/* 1 = clean copy written, out = its path; 0 = load rom_path as it is. */
int  games_m3u_prepare(const char *rom_path, char *out, size_t cap);
void games_m3u_cleanup(void);   /* removes the copy (games_archive_cleanup calls it) */
