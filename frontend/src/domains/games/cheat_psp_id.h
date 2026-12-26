/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Disc id of a PSP game, read from its PARAM.SFO (docs/ux/cheats.md). */
#include <stddef.h>

/* "ucus 12345" (the cheat index key) for an .iso, .cso or .pbp; a few small
 * reads. Returns 0 for anything else and for damaged files. */
int cheat_psp_id(const char *path, char *out, size_t cap);
