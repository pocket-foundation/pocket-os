/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Private to core/font.c + core/font_cache.c: face table and glyph cache. */

#include "core/font.h"

#include <ft2build.h>
#include FT_FREETYPE_H

/* Face slots: match the public FONT_* styles. */
enum { FS_BOLD = 0, FS_SERIF, FS_REG, FS_SEMI, FS_MED, FS_BI, FS_IT, FS_SI, FS_SB, FS_PX, FS_MONO, FS_COUNT };

/* Cached glyph id: a Unicode code point, or FG_INDEX | glyph index (e.g. the
 * tabular-figure glyphs "zero.tf".."nine.tf"). */
#define FG_INDEX 0x80000000u

typedef struct {
    SDL_Texture *tex;     /* white + coverage alpha; NULL for blank glyphs */
    short left, top;      /* bitmap bearing (FreeType bitmap_left / bitmap_top) */
    short w, h;           /* bitmap size */
    short adv;            /* hinted advance in whole px */
    unsigned char ok;     /* 0 = FreeType failed: draws nothing, advance 0 */
    unsigned char need_tex; /* bitmap not uploaded yet (measured before any draw) */
    unsigned char missing;  /* FS_PX only: the face has no glyph (drawn with Inter) */
    unsigned char face;     /* FGF_*: the face the glyph came from */
} font_glyph_t;

/* Glyph source. The cache key is (slot, px, id) and the face is a pure function
 * of it (the slot's face when it has the code point, else the CJK fallback), so
 * the entry records it: the lazy texture upload re-loads from the right face. */
enum { FGF_MAIN = 0, FGF_CJK = 1 };

typedef struct font_cache font_cache_t;

struct font_ctx {
    FT_Library    ft;
    FT_Face       face[FS_COUNT];
    int           cur_px[FS_COUNT];   /* last FT_Set_Pixel_Sizes per slot */
    FT_UInt       tf[FS_COUNT][10];   /* tabular digit glyph ids (0 = none) */
    font_cache_t *cache;
    int           look;               /* ui_dots() the sans faces were loaded for */
    /* Experimental pixel face (core/font_pixel.c); FS_PX is NULL when off. */
    int           px_unit;            /* font units per grid pixel (0 = not a strict grid) */
    int           px_cap;             /* cap height: grid pixels, or font units when px_unit = 0 */
    int           px_upem;
    int           px_all;             /* POCKETOS_FONT_PIXEL_ALL: every Inter style */
    int           px_bold;            /* pixel bold on (POCKETOS_FONT_PIXEL_BOLD != 0) */
    unsigned      px_roles;           /* FD_* bit mask */
    /* CJK fallback face (core/font_fallback.c), opened on first use. */
    FT_Face       cjk;
    int           cjk_px;             /* last FT_Set_Pixel_Sizes on it */
    int           cjk_tried;          /* 1 once a load was attempted (found or not) */
};

/* core/font_fallback.c: 1 when `id` (a code point) is missing from the slot's
 * face and the CJK face has it (opens that face on first call). */
int          font_fb_pick(font_ctx_t *ctx, int slot, unsigned id);
/* Loads + renders cp from the CJK face at px, styled for `slot` (emboldened /
 * sheared); NULL on failure. */
FT_GlyphSlot font_fb_load(font_ctx_t *ctx, int slot, int px, unsigned cp);
void         font_fb_quit(font_ctx_t *ctx);

/* core/font_pixel.c */
void font_pixel_init(font_ctx_t *ctx);
/* Cache "px" for FS_PX: the grid scale (grid faces) or the pixel size whose cap
 * height matches Inter's at `px`. Identity for every other slot. */
int  font_pixel_px(const font_ctx_t *ctx, int slot, int px);
/* Sets the FS_PX face size for a cache px from font_pixel_px(); FT load flags. */
void font_pixel_size(font_ctx_t *ctx, int cpx);
int  font_pixel_load_flags(const font_ctx_t *ctx);
/* Pixel bold (FONT_PIXEL_BOLD, or a bold Inter style under POCKETOS_FONT_PIXEL_ALL):
 * px the glyph is drawn again to the right (one grid pixel); 0 = regular. */
int  font_pixel_bold(const font_ctx_t *ctx, int style, int cpx);

/* Returns the cached glyph (never NULL when ctx->cache exists and the face is
 * loaded; NULL otherwise). `r` may be NULL (measure only): the texture is then
 * created with the renderer of the most recent draw, or on the next draw.
 * Passing a different renderer than the cached one flushes every texture. */
const font_glyph_t *fcache_get(font_ctx_t *ctx, SDL_Renderer *r, int slot, int px, unsigned id);
font_cache_t *fcache_new(void);
void          fcache_free(font_cache_t *c);
/* Destroys every cached texture and entry (renderer change / shutdown). */
void          fcache_flush(font_cache_t *c);
/* Tabular cell (widest of 0-9) memo for faces without ".tf" glyphs; 0 = miss. */
int           fcache_cell_get(font_cache_t *c, int slot, int px);
void          fcache_cell_put(font_cache_t *c, int slot, int px, int cell);
