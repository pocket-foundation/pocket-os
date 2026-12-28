/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef GAMES_ARCHIVE_H
#define GAMES_ARCHIVE_H
#include <stddef.h>

/* Zipped-ROM support for the in-process libretro host. Cores that cannot open
 * archives get the first supported member extracted into a private temp dir. */

#define GAMES_ARCHIVE_MAX_BYTES (256u * 1024u * 1024u) /* per extracted member */
#define GAMES_ARCHIVE_MAX_LOAD (64u * 1024u * 1024u)   /* games_archive_load() */
#define GAMES_ARCHIVE_MAX_ENTRIES 4096                 /* central-directory entries scanned */

/* 1 when the core must receive the archive itself (fbneo / mame / neogeo). */
int  games_archive_core_keeps(const char *core_so);
/* 1 when rom_path has a .zip / .7z extension (case-insensitive). */
int  games_archive_is_archive(const char *rom_path);
/* Extract the first member whose extension is in `exts` ("gb|gbc|..."; NULL or ""
 * accepts any) into <tmp>/pocketos/rom-cache/<hash>/. 0 on success, out_path set. */
int  games_archive_extract(const char *zip_path, const char *exts, char *out_path, size_t cap,
                           char *err, size_t err_cap);
/* retroarch_start helper: 0 = load rom_path as-is, 1 = extracted into xpath, -1 = error (err set). */
int  games_archive_prepare(const char *rom_path, const char *core_so, const char *exts, char *xpath, size_t cap,
                           char *err, size_t err_cap);
/* The whole file in memory (free() it), for cores that do not read it themselves. NULL = unreadable or empty. */
void *games_archive_read(const char *path, size_t *size);
/* The same for the first supported member of a zip, without a file on the card. Any thread. */
void *games_archive_load(const char *zip_path, const char *exts, size_t *size);
/* Remove the extracted ROM + its directory (also run atexit; stale dirs are purged on next extract). */
void games_archive_cleanup(void);

#endif
