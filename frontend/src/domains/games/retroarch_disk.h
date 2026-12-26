/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <stddef.h>

/* Disk control for multi-disc games (libretro environment 13 / 57 / 58). The
 * core hands over its callbacks; the pause drawer's disc row swaps discs with
 * them (eject, pick, insert). With the ext interface (version 1) the last disc
 * is remembered in <saves>/<rom>.ldci (RetroArch's file and format) and handed
 * back through set_initial_image before the next load, so a game and its
 * quick-resume state come back on the disc they left. UI thread only. */

int  ra_disk_env(unsigned cmd, void *data);   /* -1 = not a disk command, else the reply */
void ra_disk_reset(void);                     /* forget the core (before set_environment, on stop) */
/* After retro_init, before retro_load_game: remember where the record lives, and
 * pass the last disc back to the core. */
void ra_disk_begin(const char *dir, const char *old_dir, const char *rom_stem);   /* old_dir: read when dir has no record */

int  ra_disk_count(void);                     /* discs, 0 when the core has no disk interface */
int  ra_disk_index(void);                     /* disc in the drive, 0-based */
/* The core's label for a disc ("Final Fantasy VII (USA) (Disc 2)"), else its file
 * name without extension, else "". */
void ra_disk_label(int idx, char *out, size_t cap);
int  ra_disk_insert(int idx);                 /* 0 = disc idx is in the drive */
