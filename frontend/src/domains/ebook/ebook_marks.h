/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Bookmarks of the open book, kept in RAM and written through to the
 * position cache (ebook_store.c) on every change. EPUB marks are chapter +
 * text offset; comic / PDF marks are page index + 0. Sorted by position. */
#include "domains/ebook/ebook_store.h"

void bm_open(const char *book);
void bm_close(void);
int  bm_count(void);
const es_mark_t *bm_get(int i);
/* Index of a mark in chapter ch with lo <= off < hi, or -1. */
int  bm_at(int ch, uint32_t lo, uint32_t hi);
int  bm_add(int ch, uint32_t off, int pm, const char *label);   /* 0 ok, -1 full */
void bm_remove(int i);
