/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/ebook/ebook_strip.h"

#include <stdlib.h>
#include <string.h>

#define SLOTS 32

typedef struct { int used, page, w, h, tw, full; unsigned char *rgb; } slot_t;   /* tw: raster width it was made for */

static struct {
    int    on, n, wi, vh, vec;
    int    px;            /* sideways pan, 0 unless wider than the screen */
    int    page, off;     /* anchor: page at the screen top, px into it */
    int    pend;          /* 0..9999 to apply when the anchor page's height is known, 0 none */
    int    dir;           /* last move: -1 up, else down */
    long   row;
    float *ratio;         /* height / width; 0 not seen yet, -1 can't be decoded */
    slot_t s[SLOTS];
} V;

int  sv_zoom_pct(int i) {
    static const int more[SV_ZOOMS - SV_FIT - 1] = {125, 150, 200, 300};
    if (i >= SV_ZOOMS) i = SV_ZOOMS - 1;
    return i < 0 ? 50 : i <= SV_FIT ? 50 + 5 * i : more[i - SV_FIT - 1];
}
int  sv_width_px(void) { return SV_SRC_W * sv_zoom_pct(V.wi) / 100; }
int  sv_zoom(void) { return V.wi; }
long sv_row(void) { return V.row; }
int  sv_pan_x(void) { return V.px; }
int  sv_raster_w(void) { int w = sv_width_px(); return !V.vec ? (w > SV_SRC_W ? SV_MAX_W : SV_SRC_W) : w < SV_MAX_W ? w : SV_MAX_W; }

int sv_pan(int dx) {
    int max = sv_width_px() - SV_SRC_W, x = V.px + dx, was = V.px;
    if (x > max) x = max;
    if (x < 0) x = 0;
    V.px = x;   /* the drawing shifts what it has */
    return x - was;
}

static void slot_free(slot_t *s) { free(s->rgb); memset(s, 0, sizeof(*s)); }

int sv_open(int pages, int zoom, int vector) {
    sv_close();
    V.ratio = calloc((size_t)(pages > 0 ? pages : 1), sizeof(float));
    if (!V.ratio) return -1;
    V.on = 1; V.n = pages; V.vh = 768; V.vec = vector;
    V.wi = zoom >= 0 && zoom < SV_ZOOMS ? zoom : SV_FIT;
    sv_pan((sv_width_px() - SV_SRC_W) / 2);
    return 0;
}

void sv_close(void) {
    for (int i = 0; i < SLOTS; ++i) slot_free(&V.s[i]);
    free(V.ratio);
    memset(&V, 0, sizeof(V));
    svd_free();
}

static slot_t *slot_of(int page) {
    for (int i = 0; i < SLOTS; ++i) if (V.s[i].used && V.s[i].page == page) return &V.s[i];
    return NULL;
}

static int height(int p) {
    if (V.ratio[p] < 0) return SV_FAIL_H;
    if (V.ratio[p] == 0) return V.vh;
    int h = (int)(V.ratio[p] * (float)sv_width_px() + 0.5f);
    return h < 1 ? 1 : h;
}

static int ready(int p) { return V.ratio[p] < 0 || slot_of(p) != NULL; }

/* Anchor inside its page; the strip never starts below the screen top nor ends above its bottom. */
static void settle(void) {
    for (int pass = 0; pass < 2; ++pass) {
        while (V.off < 0 && V.page > 0) V.off += height(--V.page);
        if (V.off < 0) V.off = 0;
        while (V.page < V.n - 1 && V.off >= height(V.page)) V.off -= height(V.page++);
        long rem = -(long)V.off;
        for (int p = V.page; p < V.n && rem < V.vh; ++p) rem += height(p);
        if (rem >= V.vh || (V.page == 0 && V.off == 0)) return;
        V.off -= (int)(V.vh - rem);
        V.pend = 0;
        V.dir = -1;   /* pulled up to the end: pages that load above grow upward */
    }
}

void sv_view(int vh) {
    if (!V.on || vh < 1 || vh == V.vh) return;
    V.vh = vh;
    settle();
    svd_invalidate();
}

void sv_seek(int page, int off) {
    if (!V.on || V.n < 1) return;
    V.page = page < 0 ? 0 : page >= V.n ? V.n - 1 : page;
    if (off < 0 || off >= SV_OFF_MAX) off = 0;
    int known = V.ratio[V.page] != 0;
    V.off = known ? (int)((long)off * height(V.page) / SV_OFF_MAX) : 0;
    V.pend = known ? 0 : off;
    V.dir = 1;
    settle();
    svd_invalidate();
}

void sv_top(int *page, int *off) {
    *page = V.page;
    *off = V.pend ? V.pend : (int)((long)V.off * SV_OFF_MAX / height(V.page));
}

/* Page and px into it at screen row y. */
static int page_at(int y, int *into) {
    int p = V.page, o = V.off + y;
    while (p < V.n - 1 && o >= height(p)) o -= height(p++);
    *into = o;
    return p;
}

int sv_centre(int *pct, int *tall) {
    int o, p = page_at(V.vh / 2, &o), h = height(p);
    if (pct) *pct = o >= h ? 100 : (int)((long)o * 100 / h);
    if (tall) *tall = h > 2 * V.vh;
    return p;
}

void sv_set_zoom(int idx) {
    if (!V.on || idx < 0 || idx >= SV_ZOOMS || idx == V.wi) return;
    int o, p = page_at(V.vh / 2, &o);
    double f = (double)o / height(p);
    int w0 = sv_width_px(), mid = w0 > SV_SRC_W ? V.px + SV_SRC_W / 2 : w0 / 2;
    V.wi = idx;
    V.px = 0;
    sv_pan((int)((double)mid * sv_width_px() / w0) - SV_SRC_W / 2);
    if (!V.pend) { V.page = p; V.off = (int)(f * height(p)) - V.vh / 2; }
    settle();
    svd_invalidate();
}

/* Distance from anchor (p0, o0) to (p1, o1), positive downward. */
static long dist(int p0, int o0, int p1, int o1) {
    long d = o1 - o0;
    for (int p = p0; p < p1; ++p) d += height(p);
    for (int p = p1; p < p0; ++p) d -= height(p);
    return d;
}

int sv_scroll(int dy) {
    if (!V.on || !dy) return 0;
    int p0 = V.page, o0 = V.off;
    V.off += dy;
    V.dir = dy < 0 ? -1 : 1;
    settle();
    /* A page that isn't loaded stops the strip once it fills the screen: nothing is skipped unseen. */
    if (dy > 0) {
        int p = p0;
        while (p < V.page && ready(p)) ++p;
        if (!ready(p)) {
            int lim = p == p0 ? o0 : 0;
            if (p < V.page || V.off > lim) { V.page = p; V.off = lim; settle(); }
        }
    } else {
        int p = p0;
        while (p > V.page && ready(p)) --p;
        if (!ready(p)) {
            int lim = height(p) - V.vh;
            if (lim < 0) lim = 0;
            if (p == p0 && o0 < lim) lim = o0;
            if (p > V.page || V.off < lim) { V.page = p; V.off = lim; settle(); }
        }
    }
    V.dir = dy < 0 ? -1 : 1;   /* settle() may have touched it at the end */
    long d = dist(p0, o0, V.page, V.off);
    if (d) V.pend = 0;
    V.row += d;
    return (int)d;
}

int sv_at_end(void) {
    if (!V.on) return 0;
    long rem = -(long)V.off;
    for (int p = V.page; p < V.n; ++p) {
        if (!ready(p)) return 0;
        rem += height(p);
        if (rem > V.vh) return 0;
    }
    return 1;
}

int sv_permille(void) {
    if (sv_at_end()) return 1000;
    int p, o;
    sv_top(&p, &o);
    int pm = (int)(((double)p + (double)o / SV_OFF_MAX) * 1000.0 / V.n);
    return pm > 994 ? 994 : pm;   /* 995 counts as finished (ebook_screen.c) */
}

int sv_visible(int i, sv_vis_t *v) {
    int y = -V.off;
    for (int p = V.page; V.on && p < V.n && y < V.vh; ++p) {
        int h = height(p);
        if (i-- == 0) {
            const slot_t *s = slot_of(p);
            *v = (sv_vis_t){p, y, h, V.ratio[p] < 0 ? SV_BROKEN : s ? SV_SHOWN : SV_WAIT,
                            s ? s->rgb : NULL, s ? s->w : 0, s ? s->h : 0};
            return 1;
        }
        y += h;
    }
    return 0;
}

void sv_visible_off(const sv_vis_t *v, uint32_t *lo, uint32_t *hi) {
    int a = v->y < 0 ? -v->y : 0, b = V.vh - v->y;
    if (b > v->h) b = v->h;
    *lo = (uint32_t)((long)a * SV_OFF_MAX / v->h);
    *hi = (uint32_t)((long)b * SV_OFF_MAX / v->h);
    if (*hi <= *lo) *hi = *lo + 1;
}

/* Pages kept: two screens behind, four ahead. */
static void range(int *lo, int *hi) {
    int y = V.off;
    *lo = *hi = V.page;
    while (*lo > 0 && y < 2 * V.vh) y += height(--*lo);
    y = -V.off + height(*hi);
    while (*hi < V.n - 1 && y < 4 * V.vh) y += height(++*hi);
}

int sv_wanted(int page, int raster_w) {
    if (!V.on || raster_w != sv_raster_w()) return 0;
    int lo, hi;
    range(&lo, &hi);
    return page >= lo && page <= hi;
}

/* Never decoded, or made for another zoom (a comic page in its own size serves them all). */
static int need(int p) {
    const slot_t *s = slot_of(p);
    return s ? !s->full && s->tw != sv_raster_w() : !ready(p);
}

int sv_want(void) {
    if (!V.on) return -1;
    int lo, hi, y;
    range(&lo, &hi);
    long held = 0;
    int spare = 0;
    for (int i = 0; i < SLOTS; ++i) {
        slot_t *s = &V.s[i];
        if (s->used && (s->page < lo || s->page > hi)) slot_free(s);
        if (s->used) held += (long)s->w * s->h * 3; else ++spare;
    }
    y = -V.off;
    int p = V.page;
    for (; p < V.n && y < V.vh; y += height(p++)) if (!ready(p)) return p;   /* blank ones before blurred ones */
    for (p = V.page, y = -V.off; p < V.n && y < V.vh; y += height(p++)) if (need(p)) return p;
    if (held > SV_PRELOAD || !spare) return -1;
    for (; p < V.n && y < 3 * V.vh; y += height(p++)) if (need(p)) return p;
    y = -V.off;
    for (p = V.page - 1; p >= 0 && y > -V.vh; --p) {
        if (need(p)) return p;
        y -= height(p);
    }
    return -1;
}

static int on_screen(int page) {
    sv_vis_t v;
    for (int i = 0; sv_visible(i, &v); ++i) if (v.page == page) return 1;
    return 0;
}

void sv_store(sv_job_t *j) {
    int p = j->page;
    if (!V.on || p < 0 || p >= V.n) { free(j->rgb); j->rgb = NULL; return; }
    int seen = on_screen(p), h0 = height(p);
    if (!j->rgb || j->w < 1 || j->h < 1) {
        free(j->rgb);
        slot_t *s = slot_of(p);
        if (s) s->tw = j->strip_w;   /* keep showing what it has, and don't ask again */
        else V.ratio[p] = -1;
    } else {
        slot_t *s = slot_of(p);
        for (int i = 0; !s && i < SLOTS; ++i) if (!V.s[i].used) s = &V.s[i];
        if (!s) {   /* full: the page farthest from the anchor goes */
            s = &V.s[0];
            for (int i = 1; i < SLOTS; ++i) if (abs(V.s[i].page - V.page) > abs(s->page - V.page)) s = &V.s[i];
        }
        slot_free(s);
        *s = (slot_t){1, p, j->w, j->h, j->strip_w, j->full, j->rgb};
        if (V.ratio[p] <= 0) V.ratio[p] = (float)j->h / (float)j->w;   /* once: a re-decode never shifts the strip */
    }
    j->rgb = NULL;
    if (p == V.page) {
        int h1 = height(p);
        if (V.pend && V.ratio[p] > 0) V.off = (int)((long)V.pend * h1 / SV_OFF_MAX);
        else if (V.dir < 0) V.off += h1 - h0;   /* reached from below: it grows upward */
        V.pend = 0;
    }
    if (seen) { settle(); svd_invalidate(); }
}
