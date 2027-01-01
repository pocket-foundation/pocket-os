/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Which regions a Saturn disc is made for, as its first sector says: cheat codes fit one of them only (docs/ux/cheats.md). */
#include <stddef.h>

/* " (USA)", " (Europe)" or " (Japan)", the first of them it is for; "" = not a Saturn disc or not readable.
 * path: .chd, .cue, .ccd, .mds or .iso. Opens one file and reads one sector. */
const char *cheat_sat_region(const char *path);
const char *cheat_sat_region_of(const unsigned char *sector, size_t n);   /* the sector's data, for tests */
