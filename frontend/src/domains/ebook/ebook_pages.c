/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_pages.h"
#include "domains/ebook/ebook_arc.h"
#include "domains/ebook/ebook_img.h"
#include "domains/ebook/ebook_store.h"
#include "core/companion.h"
#include "domains/ebook/ebook_strip.h"
#include "core/job1.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define PROBE_PAGE (-1)      /* job: is this comic a webtoon? */
#define TALL       2.2       /* height / width from which a page counts as a webtoon page */

static struct {
    int       open;
    pd_kind_t kind;
    char      path[512];
    ca_t      arc;
    pf_doc_t *pdf;
    int       n, gen;
    int       wi;            /* zoom step, -1 never set */
    int       probing;       /* a comic opened for the first time: its zoom is not known yet */
    int       aborted;       /* pf_abort() sent to the render in flight */
} P;

pd_kind_t pd_kind_of(const char *path) {
    const char *e = path ? strrchr(path, '.') : NULL;
    if (!e) return PD_NONE;
    if (!strcasecmp(e, ".pdf")) return PD_PDF;
    if (!strcasecmp(e, ".cbz") || !strcasecmp(e, ".cbr") || !strcasecmp(e, ".cb7") || !strcasecmp(e, ".cbt"))
        return PD_COMIC;
    return PD_NONE;
}

int pd_is_open(void) { return P.open; }
pd_kind_t pd_kind(void) { return P.open ? P.kind : PD_NONE; }
int pd_pages(void) { return P.open ? P.n : 0; }
int pd_page(void) { return P.open ? sv_centre(NULL, NULL) : 0; }
int pd_permille(void) { return P.open ? sv_permille() : 0; }
const pf_toc_t *pd_toc(int *n) { if (P.kind == PD_PDF) return pf_toc(P.pdf, n); *n = 0; return NULL; }

/* ---- worker side (no main-thread state touched) ---- */
typedef struct { pd_kind_t kind; ca_t *arc; pf_doc_t *pdf; } src_t;
static src_t g_src;

/* Webtoon: most of the first pages after the cover are long. Result in j->w. */
static void probe(const src_t *s, sv_job_t *j) {
    int seen = 0, tall = 0, n = s->arc->n;
    for (int i = n > 1 ? 1 : 0; i < n && i < 6; ++i) {
        size_t len = 0;
        int w, h;
        unsigned char *d = ca_read(s->arc, i, CA_PAGE_CAP, &len);
        if (d && ei_info(d, len, &w, &h)) { ++seen; if (h >= w * TALL) ++tall; }
        free(d);
    }
    j->w = tall * 2 > seen;
}

static void work(void *job) {
    sv_job_t *j = job;
    const src_t *s = &g_src;
    if (s->kind == PD_PDF) { j->rgb = pf_render(s->pdf, j->page, j->strip_w, SV_PAGE_PX, &j->w, &j->h); return; }
    if (j->page == PROBE_PAGE) { probe(s, j); return; }
    size_t n = 0;
    unsigned char *data = ca_read(s->arc, j->page, CA_PAGE_CAP, &n);
    if (data) {
        int w, h, keep = j->strip_w > SV_SRC_KEEP ? j->strip_w : SV_SRC_KEEP;
        j->full = ei_info(data, n, &w, &h) && w <= keep;   /* no resize pass: 0.9 s a page on the A133P */
        j->rgb = ei_decode(data, n, j->full ? 0 : j->strip_w, 0, SV_PAGE_PX, &j->w, &j->h);
    }
    free(data);
}

static void drop(void *job) { free(((sv_job_t *)job)->rgb); }
static job1_t g_worker = {.name = "reader-pages", .stack = 512 * 1024, .size = sizeof(sv_job_t), .run = work, .drop = drop};

/* ---- main thread ---- */
/* Place and zoom of the last time; 0 ok. */
static int restore(void) {
    es_state_t *st = malloc(sizeof(*st));
    if (!st) return -1;
    int page = 0, off = 0;
    P.wi = -1;
    if (es_state_load(P.path, st)) {
        if (st->ch >= 0 && st->ch < P.n) { page = st->ch; off = (int)st->off; }
        P.wi = ((st->flags >> ES_STRIP_W_SHIFT) & 15) - 1;
    }
    free(st);
    int web, pm;
    if (companion_place('B', P.path, es_when(P.path), &web, &pm) && web < P.n && web != page) { page = web; off = 0; }   /* read on in a browser */
    P.probing = P.kind == PD_COMIC && P.wi < 0;
    if (sv_open(P.n, P.wi < 0 ? SV_FIT : P.wi, P.kind == PD_PDF) != 0) return -1;
    sv_seek(page, off);
    return 0;
}

int pd_open(const char *path) {
    pd_close();
    pd_kind_t k = pd_kind_of(path);
    snprintf(P.path, sizeof(P.path), "%s", path);
    if (k == PD_COMIC) {
        if (ca_open(&P.arc, path) != 0) return -1;
        P.n = P.arc.n;
    } else if (k == PD_PDF) {
        P.pdf = pf_open(path);
        if (!P.pdf) return -1;
        P.n = pf_pages(P.pdf);
    } else {
        return -1;
    }
    P.kind = k;
    P.gen++;
    g_src = (src_t){k, &P.arc, P.pdf};
    if (restore() != 0 || job1_start(&g_worker) != 0) { pd_close(); return -1; }   /* not open yet: nothing is saved */
    P.open = 1;
    return 0;
}

void pd_save(void) {
    if (!P.open || P.probing) return;   /* nothing saved yet: the next open looks again */
    es_state_t *st = malloc(sizeof(*st));
    if (!st) return;
    es_state_load(P.path, st);          /* keeps the bookmarks */
    int off;
    sv_top(&st->ch, &off);
    st->off = (uint32_t)off;
    st->pm = pd_permille();
    st->flags = (st->flags & (ES_FLAG_RTL | ES_FLAG_FIT_PAGE)) | ES_FLAG_STRIP | (P.wi + 1) << ES_STRIP_W_SHIFT;
    es_state_save(P.path, st);
    free(st);
}

void pd_close(void) {
    pd_save();
    if (P.pdf) pf_abort(P.pdf);
    job1_stop(&g_worker);
    sv_close();
    ca_close(&P.arc);
    pf_close(P.pdf);
    int gen = P.gen;
    memset(&P, 0, sizeof(P));
    P.gen = gen;
}

void pd_goto_off(int page, int off) { if (P.open && page >= 0 && page < P.n) sv_seek(page, off); }
void pd_goto(int page) { pd_goto_off(page, 0); }

void pd_set_zoom(int idx) {
    if (!P.open || idx < 0 || idx >= SV_ZOOMS) return;
    P.probing = 0;   /* the reader chose one meanwhile */
    P.wi = idx;
    sv_set_zoom(idx);
    pd_save();
}

static void store(sv_job_t *j) {
    if (j->gen != P.gen) { free(j->rgb); return; }
    if (j->page != PROBE_PAGE) { sv_store(j); return; }
    if (!P.probing) return;
    P.probing = 0;
    P.wi = j->w ? SV_ZOOM_TALL : SV_FIT;
    sv_set_zoom(P.wi);
}

void pd_pump(int vh) {
    if (!P.open) return;
    sv_job_t j;
    sv_view(vh);
    if (job1_take(&g_worker, &j)) {   /* a render we stopped is not a damaged page: ask again */
        int ab = P.aborted;
        P.aborted = 0;
        if (!ab || j.rgb) store(&j);
    }
    if (job1_inflight(&g_worker, &j)) {
        if (P.kind == PD_PDF && !sv_wanted(j.page, j.strip_w)) { pf_abort(P.pdf); P.aborted = 1; }   /* zoomed or jumped away */
        return;
    }
    int p = P.probing ? PROBE_PAGE : sv_want();
    if (p >= 0 || P.probing) job1_submit(&g_worker, &(sv_job_t){.gen = P.gen, .page = p, .strip_w = sv_raster_w()});
}
