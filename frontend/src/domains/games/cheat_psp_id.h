/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Disc id of a PSP game, read from its PARAM.SFO (docs/ux/cheats.md). */
#include <stddef.h>

/* "ucus 12345" (the cheat index key) for an .iso, .cso or .pbp; a few small
 * reads. Returns 0 for anything else and for damaged files. */
int cheat_psp_id(const char *path, char *out, size_t cap);

/* The disc behind an .iso or .cso as one run of bytes (achievements read its program). NULL = not a PSP disc. */
void *psp_img_open(const char *path);
int   psp_img_read(void *img, unsigned long long off, void *buf, size_t len);   /* 0 = it does not have all of that */
void  psp_img_close(void *img);
