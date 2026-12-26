/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <stddef.h>

/* MD5 of a whole file as 32 lowercase hex chars (BIOS verification only: never
 * call it while browsing; games_bios.c caches results on disk). 0 = ok. */
int games_md5_file(const char *path, char out[33]);
