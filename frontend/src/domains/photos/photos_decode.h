/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Picture decoding for the Photos worker thread. Pure C (no SDL), so it is
 * safe off the main thread. Uses a private, static copy of the vendored
 * stb_image (JPEG / PNG / BMP / GIF first frame) so its failure state never
 * races with the games / reader copy on the main thread.
 *
 * Peak RAM of one decode (only one runs at a time):
 *   JPEG <= 24 MP: stb keeps the Y/Cb/Cr planes (1.5 B/px at 4:2:0) plus the
 *   RGB output (3 B/px) => ~4.5 B/px, ~110 MB for 6000x4000, then the bounded
 *   result (thumb 104 KB, view <= 12.6 MB) is made and the big buffers freed.
 *   PNG / BMP / GIF <= 12 MP: compressed file + inflated + output, ~10 B/px
 *   worst case (RGBA PNG), ~120 MB. Larger pictures are refused after
 *   stbi_info, before any pixel memory is allocated. */
#include <stdint.h>

#define PHD_OK       0
#define PHD_TOO_BIG  1
#define PHD_BAD      2

typedef struct {
    uint32_t *px;        /* ARGB8888, malloc'd: caller frees */
    int       w, h;
    int       ow, oh;    /* original size, upright */
    int       err;       /* PHD_* */
    char      taken[24]; /* EXIF DateTimeOriginal or "" */
} phd_result_t;

/* thumb != 0: crop-fill to tw x th, alpha kept.
 * thumb == 0: fit inside max_w x max_h and max_px (never upscaled), alpha
 *             flattened onto `matte` (0xAARRGGBB).
 * EXIF orientation (JPEG) is applied either way. Returns out->err. */
int phd_load(const char *path, int thumb, int tw, int th, int max_w, int max_h, long max_px,
             uint32_t matte, phd_result_t *out);
