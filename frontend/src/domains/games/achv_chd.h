/* SPDX-License-Identifier: AGPL-3.0-only */
/* One track of a packed disc (.chd) for the fingerprint of a PlayStation, PSP or Dreamcast game (vendor/libchdr).
 * Any thread; a disc belongs to one thread at a time. */
#pragma once
#include <stddef.h>
#include <stdint.h>

int    achv_chd_is(const char *path);
/* A track number, or one of these (the numbers of rc_hash.h). NULL: damaged, or no such track. */
#define ACHV_CHD_DATA    ((uint32_t)-1)   /* the first with data */
#define ACHV_CHD_LAST    ((uint32_t)-2)
#define ACHV_CHD_LARGEST ((uint32_t)-3)
void  *achv_chd_open(const char *path, uint32_t track);
uint32_t achv_chd_first(void *disc);      /* the track's first sector, counted from the start of the disc */
size_t achv_chd_read(void *disc, uint32_t sector, void *buf, size_t n);   /* at most the 2048 bytes of one sector; 0 = failed */
void   achv_chd_close(void *disc);
