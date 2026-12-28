/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Which game this is for retroachievements.org: a fingerprint of its file, worked out on a worker
 * (a disc's program can be many MB). Compressed PSP discs (.cso) are read too. */
#include <stddef.h>
#include <stdint.h>

/* Takes over data (NULL = the game reads its file itself). 0 = started. */
int achv_hash_start(uint32_t console, const char *path, void *data, size_t size);
int achv_hash_take(char out[33]);   /* 1 = finished; "" = no fingerprint for this file */
/* The same at once, on the caller's own worker (data NULL = from the file). "" = none. */
void achv_hash_file(uint32_t console, const char *path, const void *data, size_t size, char out[33]);
