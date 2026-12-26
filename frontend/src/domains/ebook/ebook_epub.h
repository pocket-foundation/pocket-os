/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* EPUB package: container.xml -> OPF (title, author, spine, cover id) and the
 * table of contents (EPUB 3 nav.xhtml, else EPUB 2 toc.ncx). Holds only the
 * zip directory, the spine and the TOC; chapters are inflated on demand. */
#include "domains/ebook/ebook_zip.h"

#define EP_MAX_SPINE   2048
#define EP_MAX_TOC     512
#define EP_CHAPTER_CAP (8u * 1024 * 1024)   /* refuse bigger chapter files */

typedef struct { int zidx; uint32_t usize; } ep_spine_t;
typedef struct { char label[80]; int spine; unsigned char depth; } ep_toc_t;

typedef struct {
    ez_zip_t    zip;
    char        title[96], author[64];
    ep_spine_t *spine;   int nspine;
    uint64_t    total;   /* sum of spine usize: progress weights */
    ep_toc_t   *toc;     int ntoc;
    int         cover;   /* zip index of the cover image, -1 = none */
} ep_book_t;

/* 0 on success (at least one spine item). want_toc = 0 skips nav/NCX parsing. */
int  ep_open(ep_book_t *b, const char *path, int want_toc);
void ep_close(ep_book_t *b);
/* Joins `href` (relative to the directory of `base`, an in-zip path) into an
 * in-zip path: strips the #fragment, %-decodes, resolves "." / "..". */
void ep_resolve(const char *base, const char *href, char *out, size_t cap);
/* Parses the TOC (internal: ebook_toc.c). */
void ep_parse_toc(ep_book_t *b, int nav_zidx, int ncx_zidx);
