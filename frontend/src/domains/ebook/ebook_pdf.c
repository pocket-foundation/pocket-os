/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_pdf.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef POCKET_HAVE_MUPDF
#include <mupdf/fitz.h>

#define STORE_BYTES (16u << 20)   /* MuPDF resource cache (default would be 256 MB) */
#define TOC_MAX     512
/* Hard caps on everything MuPDF allocates per context (1 GB, no swap): a huge embedded
 * image (a 100 MP JPEG2000 needs > 1 GB to decode) fails the page / cover cleanly
 * instead of starving the whole system. Output pixels are malloc'd outside the cap. */
#define DOC_CAP     (160u << 20)
#define COVER_CAP   (96u << 20)
#define META_CAP    (48u << 20)

typedef struct { size_t used, cap; } budget_t;
#define HDR 16   /* keeps MuPDF's blocks 16-byte aligned */
static void *b_malloc(void *u, size_t n) {
    budget_t *b = u;
    if (n > b->cap - b->used || n > (size_t)-1 - HDR) return NULL;
    unsigned char *p = malloc(n + HDR);
    if (!p) return NULL;
    *(size_t *)p = n;
    b->used += n;
    return p + HDR;
}
static void b_free(void *u, void *q) {
    if (!q) return;
    unsigned char *p = (unsigned char *)q - HDR;
    ((budget_t *)u)->used -= *(size_t *)p;
    free(p);
}
static void *b_realloc(void *u, void *q, size_t n) {
    if (!q) return b_malloc(u, n);
    if (!n) { b_free(u, q); return NULL; }
    budget_t *b = u;
    unsigned char *p = (unsigned char *)q - HDR;
    size_t old = *(size_t *)p;
    if ((n > old && n - old > b->cap - b->used) || n > (size_t)-1 - HDR) return NULL;
    unsigned char *np = realloc(p, n + HDR);
    if (!np) return NULL;
    *(size_t *)np = n;
    b->used = b->used - old + n;
    return np + HDR;
}
/* `al` and `b` must outlive the context. */
static fz_context *capped_ctx(fz_alloc_context *al, budget_t *b, size_t cap, size_t store) {
    *b = (budget_t){0, cap};
    *al = (fz_alloc_context){b, b_malloc, b_realloc, b_free};
    return fz_new_context(al, NULL, store);
}

struct pf_doc {
    fz_alloc_context al;
    budget_t     budget;
    fz_context  *ctx;
    fz_document *doc;
    int          pages;
    pf_toc_t    *toc;
    int          ntoc;
    fz_cookie    cookie;
};

int pf_available(void) { return 1; }

/* MuPDF prints warnings and caught errors to stderr by default. */
static void quiet(fz_context *ctx) {
    fz_set_warning_callback(ctx, NULL, NULL);
    fz_set_error_callback(ctx, NULL, NULL);
}

static int page_of(fz_context *ctx, fz_document *doc, fz_location loc) {
    volatile int pg = -1;
    fz_try(ctx) pg = fz_page_number_from_location(ctx, doc, loc);
    fz_catch(ctx) pg = -1;
    return pg;
}

static int count_pages(fz_context *ctx, fz_document *doc) {
    volatile int n = 0;
    fz_try(ctx) n = fz_count_pages(ctx, doc);
    fz_catch(ctx) n = 0;
    return n;
}

static void walk(pf_doc_t *d, fz_outline *o, int depth) {
    for (; o && d->ntoc < TOC_MAX; o = o->next) {
        int pg = page_of(d->ctx, d->doc, o->page);
        if (o->title && o->title[0] && pg >= 0 && pg < d->pages) {
            pf_toc_t *t = &d->toc[d->ntoc++];
            snprintf(t->label, sizeof(t->label), "%s", o->title);
            for (char *c = t->label; *c; ++c) if ((unsigned char)*c < 0x20) *c = ' ';
            t->page = pg;
            t->depth = (unsigned char)(depth > 3 ? 3 : depth);
        }
        if (o->down && depth < 8) walk(d, o->down, depth + 1);
    }
}

static void load_toc(pf_doc_t *d) {
    fz_outline *ol = NULL;
    fz_var(ol);
    fz_try(d->ctx) ol = fz_load_outline(d->ctx, d->doc);
    fz_catch(d->ctx) ol = NULL;
    if (!ol) return;
    d->toc = calloc(TOC_MAX, sizeof(pf_toc_t));
    if (d->toc) walk(d, ol, 0);
    fz_drop_outline(d->ctx, ol);
    if (d->toc && d->ntoc == 0) { free(d->toc); d->toc = NULL; }
}

static fz_document *open_doc(fz_context *ctx, const char *path) {
    fz_document *doc = NULL;
    fz_var(doc);
    fz_try(ctx) {
        fz_register_document_handlers(ctx);
        doc = fz_open_document(ctx, path);
        if (fz_needs_password(ctx, doc)) fz_throw(ctx, FZ_ERROR_GENERIC, "encrypted");
        if (fz_count_pages(ctx, doc) <= 0) fz_throw(ctx, FZ_ERROR_GENERIC, "no pages");
    } fz_catch(ctx) {
        fz_drop_document(ctx, doc);
        doc = NULL;
    }
    return doc;
}

pf_doc_t *pf_open(const char *path) {
    pf_doc_t *d = calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->ctx = capped_ctx(&d->al, &d->budget, DOC_CAP, STORE_BYTES);
    if (d->ctx) quiet(d->ctx);
    if (d->ctx) d->doc = open_doc(d->ctx, path);
    if (!d->doc) { pf_close(d); return NULL; }
    d->pages = count_pages(d->ctx, d->doc);
    if (d->pages <= 0) { pf_close(d); return NULL; }
    load_toc(d);
    return d;
}

void pf_close(pf_doc_t *d) {
    if (!d) return;
    if (d->ctx) {
        fz_drop_document(d->ctx, d->doc);
        fz_drop_context(d->ctx);
    }
    free(d->toc);
    free(d);
}

int pf_pages(const pf_doc_t *d) { return d ? d->pages : 0; }
const pf_toc_t *pf_toc(const pf_doc_t *d, int *n) { *n = d ? d->ntoc : 0; return d ? d->toc : NULL; }
void pf_abort(pf_doc_t *d) { if (d) d->cookie.abort = 1; }

/* Renders into our own buffer (no extra copy); white paper under the page. */
static unsigned char *render(fz_context *ctx, fz_document *doc, int page, int tw, long max_px,
                             fz_cookie *ck, int *ow, int *oh) {
    unsigned char *volatile buf = NULL;
    fz_page *pg = NULL;
    fz_pixmap *pix = NULL;
    fz_device *dev = NULL;
    fz_var(pg); fz_var(pix); fz_var(dev);
    *ow = *oh = 0;
    fz_try(ctx) {
        pg = fz_load_page(ctx, doc, page);
        fz_rect b = fz_bound_page(ctx, pg);
        float pw = b.x1 - b.x0, ph = b.y1 - b.y0;
        if (pw < 1 || ph < 1) fz_throw(ctx, FZ_ERROR_GENERIC, "empty page");
        float s = (float)tw / pw;
        if ((double)pw * s * ph * s > (double)max_px) s = (float)sqrt((double)max_px / ((double)pw * ph));
        fz_matrix m = fz_scale(s, s);
        fz_irect bb = fz_round_rect(fz_transform_rect(b, m));
        int w = bb.x1 - bb.x0, h = bb.y1 - bb.y0;
        if (w < 1 || h < 1 || (long)w * h > max_px + 4L * (w + h)) fz_throw(ctx, FZ_ERROR_GENERIC, "size");
        buf = malloc((size_t)w * (size_t)h * 3);
        if (!buf) fz_throw(ctx, FZ_ERROR_GENERIC, "oom");
        memset(buf, 255, (size_t)w * (size_t)h * 3);
        pix = fz_new_pixmap_with_bbox_and_data(ctx, fz_device_rgb(ctx), bb, NULL, 0, buf);
        dev = fz_new_draw_device(ctx, fz_identity, pix);
        fz_run_page(ctx, pg, dev, m, ck);
        fz_close_device(ctx, dev);
        if (ck && ck->abort) fz_throw(ctx, FZ_ERROR_GENERIC, "aborted");
        *ow = w; *oh = h;
    } fz_always(ctx) {
        fz_drop_device(ctx, dev);
        fz_drop_pixmap(ctx, pix);
        fz_drop_page(ctx, pg);
    } fz_catch(ctx) {
        free(buf);
        *ow = *oh = 0;
        return NULL;
    }
    return buf;
}

unsigned char *pf_render(pf_doc_t *d, int page, int tw, long max_px, int *w, int *h) {
    *w = *h = 0;
    if (!d || page < 0 || page >= d->pages || tw < 1) return NULL;
    memset(&d->cookie, 0, sizeof(d->cookie));
    return render(d->ctx, d->doc, page, tw, max_px, &d->cookie, w, h);
}

int pf_meta(const char *path, char *title, size_t tcap, char *author, size_t acap) {
    fz_alloc_context al;
    budget_t b;
    fz_context *ctx = capped_ctx(&al, &b, META_CAP, 4u << 20);
    if (!ctx) return 0;
    quiet(ctx);
    fz_document *doc = open_doc(ctx, path);
    int ok = 0;
    if (doc) {
        fz_try(ctx) {
            if (fz_lookup_metadata(ctx, doc, FZ_META_INFO_TITLE, title, (int)tcap) <= 0) title[0] = '\0';
            if (fz_lookup_metadata(ctx, doc, FZ_META_INFO_AUTHOR, author, (int)acap) <= 0) author[0] = '\0';
            ok = 1;
        } fz_catch(ctx) ok = 0;
        fz_drop_document(ctx, doc);
    }
    fz_drop_context(ctx);
    return ok;
}

static fz_cookie g_cover_ck;   /* one cover render at a time (the shelf's cover worker) */
void pf_cover_abort(void) { g_cover_ck.abort = 1; }

unsigned char *pf_cover(const char *path, int tw, int *w, int *h) {
    *w = *h = 0;
    memset(&g_cover_ck, 0, sizeof(g_cover_ck));
    fz_alloc_context al;
    budget_t b;
    fz_context *ctx = capped_ctx(&al, &b, COVER_CAP, 8u << 20);
    if (!ctx) return NULL;
    quiet(ctx);
    fz_document *doc = open_doc(ctx, path);
    unsigned char *px = doc && !g_cover_ck.abort ? render(ctx, doc, 0, tw, (long)tw * tw * 2, &g_cover_ck, w, h) : NULL;
    fz_drop_document(ctx, doc);
    fz_drop_context(ctx);
    return px;
}

#else  /* no MuPDF in this build */

struct pf_doc { int unused; };
int pf_available(void) { return 0; }
pf_doc_t *pf_open(const char *path) { (void)path; return NULL; }
void pf_close(pf_doc_t *d) { (void)d; }
int pf_pages(const pf_doc_t *d) { (void)d; return 0; }
const pf_toc_t *pf_toc(const pf_doc_t *d, int *n) { (void)d; *n = 0; return NULL; }
unsigned char *pf_render(pf_doc_t *d, int page, int tw, long max_px, int *w, int *h) {
    (void)d; (void)page; (void)tw; (void)max_px; *w = *h = 0; return NULL;
}
void pf_abort(pf_doc_t *d) { (void)d; }
int pf_meta(const char *path, char *title, size_t tcap, char *author, size_t acap) {
    (void)path; (void)title; (void)tcap; (void)author; (void)acap; return 0;
}
unsigned char *pf_cover(const char *path, int tw, int *w, int *h) { (void)path; (void)tw; *w = *h = 0; return NULL; }
void pf_cover_abort(void) {}

#endif
