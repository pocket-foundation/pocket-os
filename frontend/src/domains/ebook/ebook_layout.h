/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Greedy line breaking + pagination of one chapter (ebook_text.h model) with
 * the glyph-cached font measurer. Lines store byte ranges, so a page is drawn
 * straight from the chapter text; nothing is rasterised or cached per page. */
#include "core/font.h"
#include "domains/ebook/ebook_text.h"

#include <SDL.h>

typedef struct { uint32_t off, end; int16_t y; uint8_t kind, st; } el_line_t;

typedef struct {
    el_line_t *ln;  int n, cap;
    int       *pg;  int npg, pgcap;   /* first line index of each page */
} el_layout_t;

typedef struct { int w, h, px, lh, serif; } el_metrics_t;

/* Lays out text[0..len) into pages of m->w x m->h. Always yields >= 1 page. */
int  el_build(el_layout_t *L, font_ctx_t *f, const char *text, size_t len, const el_metrics_t *m);
void el_free(el_layout_t *L);
/* Page holding byte offset `off` (0 when the layout is empty). */
int  el_page_of(const el_layout_t *L, uint32_t off);
uint32_t el_page_off(const el_layout_t *L, int page);
void el_draw_page(const el_layout_t *L, int page, font_ctx_t *f, SDL_Renderer *r, const char *text,
                  const el_metrics_t *m, int x, int y, SDL_Color ink, SDL_Color muted);
