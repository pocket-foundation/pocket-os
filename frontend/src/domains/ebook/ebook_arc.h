/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Comic archives: the page list (image entries in natural name order) and
 * per-page reads. CBZ uses the reader's own zip code (ebook_zip.c); CBR / CB7
 * / CBT go through libarchive when the build has it (POCKET_HAVE_LIBARCHIVE).
 * After ca_open the struct is read-only, so ca_read may run on a worker
 * thread while the main thread reads the page count. */
#include "domains/ebook/ebook_zip.h"

#define CA_MAX_PAGES  4096
#define CA_PAGE_CAP   (24u * 1024 * 1024)   /* compressed page image bytes */

typedef struct {
    int       zip;       /* 1: ebook_zip, 0: libarchive */
    char      path[512];
    ez_zip_t  z;
    int       n;         /* pages */
    int      *ord;       /* per page: zip entry index, or libarchive header ordinal */
    char     *names;     /* libarchive only: NUL-separated names, for the sort */
} ca_t;

/* 0 on success with at least one page. */
int  ca_open(ca_t *a, const char *path);
void ca_close(ca_t *a);
/* malloc'd bytes of page `page` (<= cap), NULL on error. */
unsigned char *ca_read(const ca_t *a, int page, size_t cap, size_t *out_len);
/* 1 when the archive kind of `path` can be opened by this build. */
int  ca_supported(const char *path);
/* Natural, case-insensitive order: "page2" < "page10". */
int  ca_natcmp(const char *a, const char *b);
