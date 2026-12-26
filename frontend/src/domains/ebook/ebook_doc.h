/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The one open EPUB: package + current chapter text + its layout. Only one
 * chapter is ever inflated and laid out at a time; navigation is lazy (the
 * next ed_layout() call loads / re-lays out what changed). */
#include "domains/ebook/ebook_epub.h"
#include "domains/ebook/ebook_layout.h"

int  ed_open(const char *path);     /* 0 ok; resumes the saved position */
void ed_close(void);                /* saves the position, frees everything */
int  ed_is_open(void);
const ep_book_t *ed_book(void);

/* Loads the target chapter and lays it out for `m` when anything changed. */
void ed_layout(font_ctx_t *f, const el_metrics_t *m);
void ed_draw(font_ctx_t *f, SDL_Renderer *r, int x, int y, SDL_Color ink, SDL_Color muted);

void ed_page(int dir);              /* +1 / -1, crossing chapter edges */
void ed_chapter(int dir);
void ed_goto(int spine);
void ed_jump(int spine, uint32_t off);   /* bookmark / search hit: chapter + text offset */
void ed_page_range(uint32_t *lo, uint32_t *hi);   /* text offsets of the page on screen */
void ed_page_snippet(char *out, size_t cap);
void ed_save(void);

int  ed_permille(void);
int  ed_chapter_idx(void);
int  ed_page_idx(void);
int  ed_page_cnt(void);
/* TOC label of the current chapter, or NULL. */
const char *ed_chapter_title(void);
