/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Reader caches under <POCKET_FILES_ROOT or /mnt/SD1>/.pocketos/reader/:
 *   <key>.meta  title / author (key: path + size + mtime)
 *   <key>.cv2   shelf cover, whole (not cropped): RGB24 that fits 204x306, or
 *               an empty marker = no cover
 *   <key>.cv3   the same for the large cover of the new look (fits 312x468)
 *   <key>.cov   the older 160x240 cover cropped to 2:3: still read, so a
 *               card that has them shows its covers at once; never written
 *   <pkey>.pos  resume position, view flags and bookmarks (key: path):
 *               "v2 chapter offset permille flags" then one "m chapter offset
 *               permille label" line per bookmark (v1 files still load)
 * For comics / PDF "chapter" is the page index; offset is 0..9999 of the page
 * height (ebook_strip.h).
 * Snapshot mode (dev_snapshot_active) neither reads nor writes any of them. */
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define ES_COV_W 160    /* the older cropped cover */
#define ES_COV_H 240
#define ES_COV2_W 204   /* the box a whole cover fits in: the Console UI shelf cover, drawn 1:1 */
#define ES_COV2_H 306
#define ES_COV3_W 312   /* the large one of the new look (reading now, about), .cv3: only for books shown there */
#define ES_COV3_H 468

#define ES_MAX_MARKS 64
#define ES_FLAG_RTL      1   /* comics once had a page view (right to left, fit page): kept as read, not used */
#define ES_FLAG_FIT_PAGE 2
#define ES_FLAG_STRIP    4   /* comic / PDF: always set (offset = 0..9999 of the page height at the screen top) */
#define ES_STRIP_W_SHIFT 6   /* 4 bits: zoom step + 1, 0 = never set (bits 3-5: unused, an older width) */

typedef struct { int ch; uint32_t off; int pm; char label[72]; } es_mark_t;
typedef struct {
    int       ch;  uint32_t off;  int pm;  int flags;
    int       nmarks;
    es_mark_t mark[ES_MAX_MARKS];
} es_state_t;

/* 1 = found (st filled); 0 = none (st zeroed). */
int  es_state_load(const char *book, es_state_t *st);
void es_state_save(const char *book, const es_state_t *st);
/* Position only; es_pos_save keeps the stored flags and bookmarks. */
time_t es_when(const char *book);   /* when the state was written, 0 = never */
int  es_pos_load(const char *book, int *chapter, uint32_t *off, int *permille);   /* 1 = found */
void es_pos_save(const char *book, int chapter, uint32_t off, int permille);
int  es_meta_load(const char *book, char *title, size_t tcap, char *author, size_t acap);
void es_meta_save(const char *book, const char *title, const char *author);
/* 1 = rgb filled (ES_COV_W x ES_COV_H), 0 = cached "no cover", -1 = not cached. */
int  es_cover_load(const char *book, unsigned char *rgb);
/* The whole cover: rgb holds up to ES_COV2_W x ES_COV2_H pixels (big: ES_COV3_W x ES_COV3_H), *w x *h are filled. Same returns. */
int  es_cover2_load(const char *book, int big, unsigned char *rgb, int *w, int *h);
void es_cover2_save(const char *book, int big, const unsigned char *rgb, int w, int h);   /* rgb NULL: no-cover marker */
