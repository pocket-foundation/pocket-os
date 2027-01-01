/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include <stddef.h>

/* ROM library (ES-DE folder layout). Systems come from the table in
 * games_systems.c (one row per ES-DE system name); ROMs are scanned from the
 * ROMS partition (see docs/rom-layout.md). */

#define GAMES_CON_COUNT   36      /* rows in the system table */
#define GAMES_MAX_ROMS    4096    /* per system; ROM arrays are heap-allocated on demand */
int games_pico8_cart(const char *path);   /* a PNG that is a PICO-8 cart (games_pico8.c) */
#define GAMES_MAX_TOTAL   12000   /* across all systems (bounds wall refs + memory) */

typedef enum {
    GAME_LAUNCH_LIBRETRO = 0,     /* in-process libretro core */
    GAME_LAUNCH_PORT     = 1,     /* ES-DE ports script (.sh); launcher hook in games_ports.c */
} game_launch_t;

typedef struct {
    const char   *folder;     /* ES-DE system name ("gba", "megadrive", "ports") */
    const char   *tag;        /* short tab/chip label ("GBA", "MD") */
    const char   *full_name;  /* "Game Boy Advance" */
    const char   *aliases;    /* "|"-separated legacy folder names (case-insensitive) */
    const char   *core_name;  /* display core name ("mGBA") */
    const char   *core_so;    /* libretro core file ("mgba_libretro.so"), NULL for ports */
    const char   *exts;       /* "|"-separated lowercase extensions (ES-DE list filtered to core support) */
    game_launch_t launch;
    SDL_Color     brand;
} game_console_t;

typedef struct {
    char   title[96];
    char   path[384];
    char   ext[8];
    char   size_str[16];
    char  *image;             /* gamelist cover/image path (heap, may be NULL) */
    char  *genre;             /* gamelist <genre>, first part, lower case (heap, may be NULL) */
    char  *maker;             /* gamelist <developer>, else <publisher> (heap, may be NULL) */
    char   players[8];        /* gamelist <players> ("1-4"), "" = unknown */
    unsigned short year;      /* gamelist <releasedate> year, 0 = unknown */
    unsigned short con;       /* system index */
    unsigned short root;      /* index into the scanned-roots list (for media lookup) */
    unsigned short playcount;
    unsigned char  favorite;
    unsigned char  finished;  /* marked as finished (games_marks.h) */
    unsigned long long lastplayed; /* gamelist <lastplayed> digits (YYYYMMDDhhmmss), 0 = never */
} game_rom_t;

/* ---- system table (games_systems.c) ---- */
const game_console_t *games_lib_console(int con_idx);
/* Maps a folder name (ES-DE name or legacy alias, any case) to a system index, or -1. */
int                   games_sys_find(const char *dirname);
/* 1 when the system's libretro core is installed (ports: always 0 until the launcher lands). */
int                   games_lib_core_ready(int con_idx);
const char           *games_core_version(const char *so);   /* games_corever.c; "" = not known */

/* ---- library (games_library.c) ---- */
void                  games_lib_rescan(void);
void                  games_lib_ensure(void);
unsigned              games_lib_gen(void);       /* another number after each scan: old ROM pointers are gone */
int                   games_lib_rom_count(int con_idx);
const game_rom_t     *games_lib_roms(int con_idx, int *out_count);
int                   games_lib_fav_count(void);
int                   games_lib_favs_in(int con_idx);      /* favorites of one system */
void                  games_lib_set_fav(int con_idx, int idx, int on);   /* in memory; games_fav.h saves */
void                  games_lib_set_done(int con_idx, int idx, int on);  /* the same, games_marks.h */
/* Display title from a file name: no folder, extension or "(...)" tags. */
void                  games_lib_title(const char *file, char *out, size_t cap);
/* Short display path hint ("SD1/roms/<system>") for empty states. */
void                  games_lib_rom_dir(int con_idx, char *out, size_t cap);
/* Roots scanned this run (for media lookup); returns NULL out of range. */
const char           *games_lib_root(int root_idx);
/* "<root>/<system folder>/<rel>" -> rel: how files on the card name a game. NULL when it is not under its root. */
const char           *games_lib_rel(const game_rom_t *rom);
int games_is_portmaster(const char *path);   /* the PortMaster app itself, not a port */
