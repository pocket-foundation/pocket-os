/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Enlarges a picture by a size that is no whole number without uneven pixels (Nintendo DS: 256 or 512 on 896).
 * A panel pixel that lies over two of the picture gets a mix of both, by how much of each it covers: all strokes of
 * a letter are equally wide, and everything else stays as sharp as it is. Pure, scripts/test-scale.sh. */
#include <stdint.h>

/* Panel pixel i of n over a picture of m (m <= n): the first picture pixel under it; f: of 128, how much of the next one. */
int  ra_area_pos(int i, int n, int m, unsigned *f);
void ra_area_row(uint32_t *d, const uint32_t *s, int n, int m);   /* one row, across */
/* f / 128 of b, the rest of a; the top byte becomes 0xFF. */
void ra_area_mix(uint32_t *d, const uint32_t *a, const uint32_t *b, int n, unsigned f);
