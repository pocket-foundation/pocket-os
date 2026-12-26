/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Minimal PNG writer (8-bit RGB, no interlace) on zlib: one IDAT, "Sub"
 * filter on every row. Used for screenshots (shell/screenshot.c); safe to call
 * from a worker thread (no SDL, no globals). */
#include <stddef.h>
#include <stdint.h>

/* Encode w x h tightly packed RGB24 pixels to a PNG in memory. Returns a
 * malloc'd buffer (caller frees) and its size in *out_len, or NULL. */
uint8_t *png_encode_rgb(const uint8_t *rgb, int w, int h, int level, size_t *out_len);
/* Encode and write to path via path.tmp + rename (never a half file).
 * 0 = written. */
int      png_write_rgb(const char *path, const uint8_t *rgb, int w, int h, int level);
