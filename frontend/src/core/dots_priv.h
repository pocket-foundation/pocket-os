/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The tables behind core/dots.c (core/dots_face.c, core/dots_art.c). */
#include <stddef.h>

typedef struct { char c; const char *rows; } dots_glyph_t;
typedef struct { const char *name, *rows; } dots_pic_t;
extern const dots_glyph_t  DOTS_FACE[];        /* ends with c = 0 */
extern const dots_pic_t    DOTS_PICS[];        /* ends with name = NULL */
extern const dots_pic_t    DOTS_ART[];         /* the same, 40 x 24 without breaks: core/dots_art.c */
extern const unsigned char DOTS_CAPS[36][7];
