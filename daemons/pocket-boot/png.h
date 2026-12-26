/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <stdint.h>

/* Writes 0xRRGGBB pixels as a 24-bit PNG (stored deflate). 0 on success. */
int png_write_rgb(const char *path, const uint32_t *px, int w, int h, int stride_px);
