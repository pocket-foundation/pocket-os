/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Core pixels (0RGB1555, XRGB8888, RGB565) to 0xFFRRGGBB, with the core's rotation. */
#include <stddef.h>
#include <stdint.h>

/* fmt: RETRO_PIXEL_FORMAT_*. rot: quarter turns counter-clockwise. dst holds w * h
 * pixels, tightly packed (h wide when rot is odd). */
void ra_pix_frame(uint32_t *dst, const void *src, unsigned w, unsigned h, size_t pitch, int fmt, unsigned rot);
