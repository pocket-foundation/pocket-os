/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <stddef.h>
/* The options a core offers (retroarch_opt_* in retroarch.h), PocketOS's own defaults
 * for some of them, and the data files a core brings along. */

/* A game starts with this core file (NULL: none runs any more): no options yet. */
void ra_opt_begin(const char *core_so);
/* The environment calls about options: -1 = not one of them, else the answer. */
int  ra_opt_env(unsigned cmd, void *data);
void ra_opt_touch(void);   /* the core asks again before its next frame */
const char *ra_opt_core(void);   /* file name of the running core, "" before the first */
/* The system folder for the core: the image's when it ships the files the core needs
 * (PPSSPP: fonts, game fixes) and the card's bios folder has no copy of its own. */
const char *ra_opt_system_dir(const char *bios_dir);

/* Where a core (file name) is installed; 1 = found. */
int ra_core_find(const char *core_so, char *out, size_t cap);
