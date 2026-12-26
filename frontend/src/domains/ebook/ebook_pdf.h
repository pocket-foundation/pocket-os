/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* PDF through MuPDF (POCKET_HAVE_MUPDF; without it every call fails and the
 * reader shows "can't open"). A document is opened on the main thread, which
 * keeps only the cached page count and outline; from then on its fz_context
 * is used by the page worker alone (MuPDF contexts are single-threaded).
 * pf_abort() may be called from any thread to stop a long render. */
#include <stddef.h>

typedef struct pf_doc pf_doc_t;
typedef struct { char label[80]; int page; unsigned char depth; } pf_toc_t;

int        pf_available(void);
pf_doc_t  *pf_open(const char *path);   /* NULL: damaged, encrypted or no pages */
void       pf_close(pf_doc_t *d);       /* the worker must be idle */
int        pf_pages(const pf_doc_t *d);
const pf_toc_t *pf_toc(const pf_doc_t *d, int *n);
/* Worker thread: renders page `page` as RGB24 at `tw` px wide (aspect kept),
 * the area capped at max_px. malloc'd, NULL on error / abort. */
unsigned char *pf_render(pf_doc_t *d, int page, int tw, long max_px, int *w, int *h);
void       pf_abort(pf_doc_t *d);         /* stops the render in progress, if any */
/* Own short-lived, memory-capped context: title / author, and a first-page
 * render for the shelf cover (the cover worker thread; one at a time).
 * pf_cover_abort() may be called from any thread to stop that render. */
int        pf_meta(const char *path, char *title, size_t tcap, char *author, size_t acap);
unsigned char *pf_cover(const char *path, int tw, int *w, int *h);
void       pf_cover_abort(void);
