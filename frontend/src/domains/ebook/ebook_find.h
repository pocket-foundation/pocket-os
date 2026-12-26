/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Search in the open EPUB: a worker thread inflates and converts one chapter
 * at a time (never more than one in RAM), matches case-insensitively (ASCII
 * folding) and appends hits with a short snippet. Cancel joins the thread;
 * it must run before the book is closed. */
#include "domains/ebook/ebook_epub.h"

#define SR_MAX_HITS 200
#define SR_QUERY    64

typedef struct { int ch; uint32_t off; char snip[112]; } sr_hit_t;

int  sr_start(const ep_book_t *b, const char *query);   /* 0 ok */
void sr_cancel(void);
int  sr_running(void);
/* Chapters searched so far / total; 1 when the hit list was cut at SR_MAX_HITS. */
void sr_progress(int *done, int *total, int *capped);
int  sr_count(void);
const sr_hit_t *sr_hit(int i);
const char *sr_query(void);
