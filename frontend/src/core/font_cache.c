/* SPDX-License-Identifier: AGPL-3.0-only */
/* Glyph cache for core/font.c: one white-alpha SDL_Texture + metrics per
 * (face slot, px size, glyph id), tinted at draw time with
 * SDL_SetTextureColorMod / AlphaMod (same approach as core/sprite.c).
 * Bounded: open-addressed table of FC_SLOTS entries. When FC_MAX glyphs or
 * FC_BYTES of texture pixels are cached (CJK text can bring thousands of
 * distinct glyphs, each larger than a Latin one), the least recently used half
 * is evicted and the rest rehashed, so a long CJK book or library never grows
 * the cache and the glyphs on screen stay. A different SDL_Renderer drops every
 * entry, so a texture is never used with (or destroyed through) another
 * renderer. Glyphs a slot's face lacks come from the CJK fallback face
 * (core/font_fallback.c); the entry records which face (FGF_*). */
#include "core/font_priv.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define FC_SLOTS 4096           /* power of two */
#define FC_MAX   2600           /* eviction threshold (load factor ~0.63) */
#define FC_BYTES (4L << 20)     /* eviction threshold: texture pixels (ARGB), ~1500 CJK glyphs at 28 px */
#define FC_CELLS 32

typedef struct {
    uint64_t     key;           /* 0 = empty */
    uint32_t     use;           /* cache tick of the last lookup (LRU age) */
    font_glyph_t g;
} fc_entry_t;

struct font_cache {
    fc_entry_t    e[FC_SLOTS];
    int           n;
    uint32_t      tick;
    long          bytes;        /* texture pixels held, w * h * 4 */
    SDL_Renderer *owner;
    struct { int slot, px, cell; } cells[FC_CELLS];
    int           cell_next;
};

font_cache_t *fcache_new(void) { return calloc(1, sizeof(font_cache_t)); }

void fcache_flush(font_cache_t *c) {
    if (!c) return;
    for (int i = 0; i < FC_SLOTS; ++i)
        if (c->e[i].key && c->e[i].g.tex) SDL_DestroyTexture(c->e[i].g.tex);
    memset(c->e, 0, sizeof(c->e));
    memset(c->cells, 0, sizeof(c->cells));
    c->n = 0;
    c->bytes = 0;
    c->owner = NULL;
}

void fcache_free(font_cache_t *c) {
    fcache_flush(c);
    free(c);
}

int fcache_cell_get(font_cache_t *c, int slot, int px) {
    for (int i = 0; c && i < FC_CELLS; ++i)
        if (c->cells[i].px == px && c->cells[i].slot == slot) return c->cells[i].cell;
    return 0;
}

void fcache_cell_put(font_cache_t *c, int slot, int px, int cell) {
    if (!c) return;
    c->cells[c->cell_next].slot = slot;
    c->cells[c->cell_next].px = px;
    c->cells[c->cell_next].cell = cell;
    c->cell_next = (c->cell_next + 1) % FC_CELLS;
}

static uint32_t hash64(uint64_t k) {
    k ^= k >> 33; k *= 0xff51afd7ed558ccdULL; k ^= k >> 33;
    return (uint32_t)k;
}

static int cmp_u32(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

static long tex_bytes(const font_glyph_t *g) { return g->tex ? (long)g->w * g->h * 4 : 0; }

/* Keeps the most recently used half (by age, wrap-safe) and rehashes it;
 * evicted textures are destroyed. */
static void evict_half(font_cache_t *c) {
    static uint32_t age[FC_SLOTS];
    int n = 0;
    for (int i = 0; i < FC_SLOTS; ++i)
        if (c->e[i].key) age[n++] = c->tick - c->e[i].use;
    fc_entry_t *keep = n ? malloc((size_t)n * sizeof(fc_entry_t)) : NULL;
    if (!keep) {
        SDL_Renderer *owner = c->owner;
        fcache_flush(c);
        c->owner = owner;
        return;
    }
    qsort(age, (size_t)n, sizeof(uint32_t), cmp_u32);
    uint32_t cut = age[n / 2];
    int k = 0;
    for (int i = 0; i < FC_SLOTS; ++i) {
        fc_entry_t *e = &c->e[i];
        if (!e->key) continue;
        if (c->tick - e->use < cut) keep[k++] = *e;
        else if (e->g.tex) SDL_DestroyTexture(e->g.tex);
    }
    memset(c->e, 0, sizeof(c->e));
    c->n = 0;
    c->bytes = 0;
    for (int j = 0; j < k; ++j) {
        uint32_t i = hash64(keep[j].key) & (FC_SLOTS - 1);
        while (c->e[i].key) i = (i + 1) & (FC_SLOTS - 1);
        c->e[i] = keep[j];
        c->n++;
        c->bytes += tex_bytes(&keep[j].g);
    }
    free(keep);
}

/* Loads + renders id for the slot from `face` (FGF_*); NULL on failure. */
static FT_GlyphSlot load(font_ctx_t *ctx, int slot, int px, unsigned id, int from) {
    if (from == FGF_CJK) return font_fb_load(ctx, slot, px, id);
    FT_Face face = ctx->face[slot];
    if (ctx->cur_px[slot] != px) {
        if (slot == FS_PX) font_pixel_size(ctx, px);   /* px = grid scale (core/font_pixel.c) */
        else FT_Set_Pixel_Sizes(face, 0, (FT_UInt)px);
        ctx->cur_px[slot] = px;
    }
    FT_Int32 fl = slot == FS_PX ? font_pixel_load_flags(ctx) : FT_LOAD_RENDER;
    int err = (id & FG_INDEX) ? FT_Load_Glyph(face, id & ~FG_INDEX, fl) : FT_Load_Char(face, (FT_ULong)id, fl);
    return err ? NULL : face->glyph;
}

/* Uploads the bitmap in face->glyph as white + alpha coverage. */
static SDL_Texture *upload(SDL_Renderer *r, const FT_Bitmap *bm) {
    int w = (int)bm->width, h = (int)bm->rows;
    if (w <= 0 || h <= 0) return NULL;
    Uint32 *px = malloc((size_t)w * (size_t)h * sizeof(Uint32));
    if (!px) return NULL;
    for (int y = 0; y < h; ++y) {
        const unsigned char *src = bm->buffer + (long)y * bm->pitch;
        Uint32 *dst = px + (size_t)y * (size_t)w;
        if (bm->pixel_mode == FT_PIXEL_MODE_MONO) {
            for (int x = 0; x < w; ++x)
                dst[x] = ((src[x >> 3] >> (7 - (x & 7))) & 1) ? 0xFFFFFFFFu : 0x00FFFFFFu;
        } else {
            for (int x = 0; x < w; ++x) dst[x] = ((Uint32)src[x] << 24) | 0x00FFFFFFu;
        }
    }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) {
        SDL_UpdateTexture(t, NULL, px, w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    free(px);
    return t;
}

const font_glyph_t *fcache_get(font_ctx_t *ctx, SDL_Renderer *r, int slot, int px, unsigned id) {
    font_cache_t *c = ctx ? ctx->cache : NULL;
    if (!c || slot < 0 || slot >= FS_COUNT || !ctx->face[slot]) return NULL;
    if (px < 1) px = 1;
    if (px > 4095) px = 4095;
    if (r && r != c->owner) {
        /* Different renderer: the old textures belong to (and die with) the old
         * renderer, so drop them without calling into it. font_flush_cache()
         * before SDL_DestroyRenderer frees them properly. */
        if (c->owner) { memset(c->e, 0, sizeof(c->e)); c->n = 0; c->bytes = 0; }
        c->owner = r;
    }
    uint64_t key = ((uint64_t)(slot + 1) << 44) | ((uint64_t)px << 32) | id;
    uint32_t i = hash64(key) & (FC_SLOTS - 1);
    while (c->e[i].key && c->e[i].key != key) i = (i + 1) & (FC_SLOTS - 1);
    fc_entry_t *e = &c->e[i];
    c->tick++;
    if (e->key == key) {
        e->use = c->tick;
        FT_GlyphSlot gs;
        if (e->g.need_tex && c->owner && (gs = load(ctx, slot, px, id, e->g.face))) {
            e->g.tex = upload(c->owner, &gs->bitmap);
            e->g.need_tex = 0;
            c->bytes += tex_bytes(&e->g);
        }
        return &e->g;
    }
    if (c->n >= FC_MAX || c->bytes > FC_BYTES) {
        while (c->n > 0 && (c->n >= FC_MAX || c->bytes > FC_BYTES)) evict_half(c);
        return fcache_get(ctx, r, slot, px, id);
    }
    e->key = key;
    e->use = c->tick;
    c->n++;
    memset(&e->g, 0, sizeof(e->g));
    if (slot == FS_PX && !(id & FG_INDEX) && !FT_Get_Char_Index(ctx->face[slot], (FT_ULong)id)) {
        e->g.ok = e->g.missing = 1;   /* run() draws it with Inter */
        return &e->g;
    }
    if (font_fb_pick(ctx, slot, id)) e->g.face = FGF_CJK;
    FT_GlyphSlot g = load(ctx, slot, px, id, e->g.face);
    if (!g) return &e->g;
    e->g.ok = 1;
    /* unhinted pixel advances are whole grid steps give or take a rounding ulp */
    e->g.adv = (short)((g->advance.x + (slot == FS_PX ? 32 : 0)) >> 6);
    e->g.left = (short)g->bitmap_left;
    e->g.top = (short)g->bitmap_top;
    e->g.w = (short)g->bitmap.width;
    e->g.h = (short)g->bitmap.rows;
    if (e->g.w > 0 && e->g.h > 0) {
        if (c->owner) { e->g.tex = upload(c->owner, &g->bitmap); c->bytes += tex_bytes(&e->g); }
        else e->g.need_tex = 1;
    }
    return &e->g;
}
