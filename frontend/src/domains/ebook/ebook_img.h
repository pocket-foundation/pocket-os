/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Image decoding for the reader (covers, comic pages): a private, static
 * stb_image copy (JPEG, PNG, BMP, GIF first frame). Re-entrant: stb keeps its
 * failure reason thread-local and the reader never touches stb's global
 * flags, so the page worker and the main thread may decode at the same time. */
#include <stddef.h>

#define EI_MAX_DIM    32768               /* webtoon pages are long; the pixel caps bound the memory */
#define EI_MAX_SRC_PX (20L * 1024 * 1024)   /* refuse sources above ~20 MP before decoding */

/* Decodes `data` to RGB24 no larger than max_w x max_h and max_px pixels
 * (aspect kept, area-averaged downscale, never upscaled). malloc'd, NULL on
 * any error or an oversized / malformed source. */
unsigned char *ei_decode(const unsigned char *data, size_t n, int max_w, int max_h, long max_px,
                         int *out_w, int *out_h);
/* 1 and the source size when `data` looks like a decodable image. */
int  ei_info(const unsigned char *data, size_t n, int *w, int *h);
/* Area-averages the crop (cx, cy, cw, ch) of an RGB24 src (sw wide) into dst
 * (dw x dh RGB24). Pixels are replicated when the crop is smaller. */
void ei_scale_rgb(const unsigned char *src, int sw, int sh, int cx, int cy, int cw, int ch,
                  unsigned char *dst, int dw, int dh);
/* Crops src to 2:3 around its centre and scales it to dw x dh (shelf covers). */
void ei_cover(const unsigned char *src, int w, int h, unsigned char *dst, int dw, int dh);
/* The whole picture inside bw x bh (dst holds bw x bh RGB24; *dw x *dh are
 * filled). A picture within 8 % of the box's shape fills it, trimmed at the
 * edges; any other shape is fitted whole, never cropped. One exception: a
 * picture more than twice as tall as the box's shape is a scroll strip, not a
 * cover (a webtoon's first page), and its top fills the box. */
void ei_fit(const unsigned char *src, int w, int h, unsigned char *dst, int bw, int bh, int *dw, int *dh);
