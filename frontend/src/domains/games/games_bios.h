/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <stddef.h>

/* Missing-BIOS check (requirements §6.5, docs/libretro-cores.md "BIOS files").
 * Files live in <POCKET_FILES_ROOT>/bios (/mnt/SD1/bios); Neo Geo's neogeo.zip
 * may also sit next to the games or in bios/fbneo/. Cost: stat + size per file;
 * MD5 once per (path, size, mtime), cached in <prefs dir>/bios-md5.cache.
 * Nothing here runs at boot or while browsing: only games_bios_scan (opening the
 * games app, for the shelf stickers; a system tab; the bios sheet) and
 * games_bios_launch (pressing A on a game). */

enum { BIOS_REQUIRED = 0, BIOS_ANY = 1, BIOS_OPTIONAL = 2 };      /* group need */
enum { BIOS_OK = 0, BIOS_MISSING, BIOS_BAD, BIOS_UNCHECKED };       /* file status */
/* System summary (only unconditional required groups count). */
enum { BIOS_SYS_NONE = 0, BIOS_SYS_OK, BIOS_SYS_MISSING, BIOS_SYS_BAD, BIOS_SYS_UNKNOWN };

#define BIOS_MAX_FILES 6

typedef struct { const char *name; unsigned size; const char *md5[2]; } bios_file_t;
typedef struct {
    const char *systems;    /* "|"-separated ES-DE folders */
    const char *exts;       /* only games with these extensions need it; NULL = every game */
    int         need;       /* BIOS_REQUIRED (every file), BIOS_ANY (one of), BIOS_OPTIONAL */
    int         hle;        /* the core has a built-in fallback: "launch anyway" is safe */
    int         near_rom;   /* also looked up next to the game and in bios/fbneo/ (arcade sets) */
    bios_file_t files[BIOS_MAX_FILES];
} bios_group_t;

/* The bios folder (<POCKET_FILES_ROOT>/bios, /tmp/pocketos/bios without a card). */
void games_bios_dir(char *out, size_t cap);
/* Groups for a system folder: fills up to cap pointers, returns the count. */
int  games_bios_groups(const char *system, const bios_group_t **out, int cap);
/* Status of one file of a group (stat + cached MD5). rom_dir: the game's folder or NULL. */
int  games_bios_file_status(const bios_group_t *g, int file, const char *rom_dir);
/* Stat + hash the files of a system and remember its summary. */
void games_bios_scan(int con);
/* Summary from the last scan; BIOS_SYS_UNKNOWN when the system was never scanned. */
int  games_bios_sys_status(int con);
/* Drops remembered summaries (rescan / new files) and the "start anyway" choices. */
void games_bios_invalidate(void);
/* "start anyway" on a file that doesn't match: later launches of that system skip
 * the sheet until games_bios_invalidate() (this session only; stickers still warn). */
void games_bios_accept_bad(int con);

/* Launch check for one game. Returns BIOS_OK, BIOS_MISSING or BIOS_BAD and fills
 * `files` with the file name(s) to show ("bios_CD_U.bin, bios_CD_E.bin or bios_CD_J.bin")
 * and *hle with whether the core can run without it. */
int  games_bios_launch(int con, const char *rom_path, char *files, size_t cap, int *hle);
