/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_epub.h"
#include "domains/ebook/ebook_xml.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define OPF_CAP   (2u * 1024 * 1024)
#define MAN_MAX   4096

enum { MF_IMAGE = 1, MF_NAV = 2, MF_COVER = 4, MF_NCX = 8, MF_COVERISH = 16 };
typedef struct { uint32_t id; int zidx; unsigned char fl; } man_t;

static uint32_t hash_id(const char *s) {
    uint32_t h = 2166136261u;
    for (; *s; ++s) h = (h ^ (unsigned char)*s) * 16777619u;
    return h;
}

void ep_resolve(const char *base, const char *href, char *out, size_t cap) {
    char tmp[1024];
    size_t o = 0;
    const char *slash = strrchr(base, '/');
    if (href[0] != '/' && slash) {
        size_t dl = (size_t)(slash - base) + 1;
        if (dl >= sizeof(tmp)) dl = 0;
        memcpy(tmp, base, dl); o = dl;
    }
    for (const char *p = href[0] == '/' ? href + 1 : href; *p && *p != '#' && *p != '?' && o + 1 < sizeof(tmp); ++p) {
        if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
            char hx[3] = {p[1], p[2], 0};
            int c = (int)strtol(hx, NULL, 16);
            tmp[o++] = c ? (char)c : '_';
            p += 2;
        } else {
            tmp[o++] = *p;
        }
    }
    tmp[o] = '\0';
    /* normalise segments into out */
    size_t w = 0;
    if (cap) out[0] = '\0';
    char *save = NULL;
    for (char *seg = strtok_r(tmp, "/", &save); seg; seg = strtok_r(NULL, "/", &save)) {
        if (!strcmp(seg, ".")) continue;
        if (!strcmp(seg, "..")) {
            while (w > 0 && out[w - 1] != '/') --w;
            if (w > 0) --w;
            out[w] = '\0';
            continue;
        }
        size_t sl = strlen(seg);
        if (w + (w ? 1 : 0) + sl + 1 > cap) break;
        if (w) out[w++] = '/';
        memcpy(out + w, seg, sl);
        w += sl;
        out[w] = '\0';
    }
}

static int find_opf(const ez_zip_t *z, char *opf, size_t cap) {
    int ci = ez_find(z, "META-INF/container.xml");
    size_t n = 0;
    char *xml = ci >= 0 ? ez_read(z, ci, 65536, &n) : NULL;
    int ok = 0;
    if (xml) {
        ex_t x; ex_init(&x, xml, n);
        while (!ok && ex_next(&x) != EX_EOF)
            if (ex_is(&x, "rootfile") && ex_attr(&x, "full-path", opf, cap) && opf[0]) ok = 1;
        free(xml);
    }
    if (ok && ez_find(z, opf) >= 0) return 1;
    for (int i = 0; i < z->n; ++i) {   /* fallback: first .opf in the archive */
        size_t l = strlen(z->ent[i].name);
        if (l > 4 && !strcasecmp(z->ent[i].name + l - 4, ".opf")) { snprintf(opf, cap, "%s", z->ent[i].name); return 1; }
    }
    return 0;
}

static void read_text(ex_t *x, char *out, size_t cap) {
    if (out[0]) return;                       /* first one wins */
    size_t o = 0;
    while (ex_next(x) == EX_TEXT && o + 8 < cap) {
        if (x->raw) {
            size_t n = (size_t)x->text_len < cap - o - 1 ? (size_t)x->text_len : cap - o - 1;
            memcpy(out + o, x->text, n); o += n; out[o] = '\0';
        } else {
            o += ex_decode(x->text, (size_t)x->text_len, out + o, cap - o);
        }
    }
    /* collapse whitespace */
    size_t w = 0; int sp = 1;
    for (size_t i = 0; out[i]; ++i) {
        unsigned char c = (unsigned char)out[i];
        if (isspace(c)) { if (!sp) out[w++] = ' '; sp = 1; }
        else { out[w++] = (char)c; sp = 0; }
    }
    while (w > 0 && out[w - 1] == ' ') --w;
    out[w] = '\0';
}

static int man_find(const man_t *m, int n, uint32_t id) {
    for (int i = 0; i < n; ++i) if (m[i].id == id) return i;
    return -1;
}

static void parse_opf(ep_book_t *b, const char *opf_path, const char *xml, size_t n, int want_toc) {
    man_t *man = calloc(MAN_MAX, sizeof(man_t));
    b->spine = calloc(EP_MAX_SPINE, sizeof(ep_spine_t));
    if (!man || !b->spine) { free(man); return; }
    int nman = 0, nav = -1, ncx = -1;
    uint32_t cover_id = 0, toc_id = 0;
    int have_cover_id = 0, have_toc_id = 0;
    char v[512], href[512], path[1024];
    ex_t x; ex_init(&x, xml, n);
    for (ex_kind_t k; (k = ex_next(&x)) != EX_EOF;) {
        if (k != EX_OPEN && k != EX_SELF) continue;
        if (ex_is(&x, "title") && k == EX_OPEN) read_text(&x, b->title, sizeof(b->title));
        else if (ex_is(&x, "creator") && k == EX_OPEN) read_text(&x, b->author, sizeof(b->author));
        else if (ex_is(&x, "meta")) {
            if (ex_attr(&x, "name", v, sizeof(v)) && !strcasecmp(v, "cover") && ex_attr(&x, "content", v, sizeof(v)))
                { cover_id = hash_id(v); have_cover_id = 1; }
        } else if (ex_is(&x, "item") && nman < MAN_MAX) {
            if (!ex_attr(&x, "id", v, sizeof(v)) || !ex_attr(&x, "href", href, sizeof(href))) continue;
            man_t *m = &man[nman];
            m->fl = 0;   /* a skipped item (file not in the zip) must not pass its flags on */
            m->id = hash_id(v);
            ep_resolve(opf_path, href, path, sizeof(path));
            m->zidx = ez_find(&b->zip, path);
            char mt[96], pr[128];
            ex_attr(&x, "media-type", mt, sizeof(mt));
            ex_attr(&x, "properties", pr, sizeof(pr));
            if (!strncasecmp(mt, "image/", 6)) m->fl |= MF_IMAGE;
            if (strstr(pr, "nav")) m->fl |= MF_NAV;
            if (strstr(pr, "cover-image")) m->fl |= MF_COVER;
            if (!strcasecmp(mt, "application/x-dtbncx+xml")) m->fl |= MF_NCX;
            for (char *c = v; *c; ++c) *c = (char)tolower((unsigned char)*c);
            if (strstr(v, "cover")) m->fl |= MF_COVERISH;
            for (char *c = path; *c; ++c) *c = (char)tolower((unsigned char)*c);
            if (strstr(path, "cover")) m->fl |= MF_COVERISH;
            if (m->zidx >= 0) nman++;
        } else if (ex_is(&x, "spine")) {
            if (ex_attr(&x, "toc", v, sizeof(v)) && v[0]) { toc_id = hash_id(v); have_toc_id = 1; }
        } else if (ex_is(&x, "itemref") && b->nspine < EP_MAX_SPINE) {
            if (!ex_attr(&x, "idref", v, sizeof(v))) continue;
            int mi = man_find(man, nman, hash_id(v));
            if (mi < 0 || (man[mi].fl & MF_IMAGE)) continue;
            ep_spine_t *s = &b->spine[b->nspine++];
            s->zidx = man[mi].zidx;
            s->usize = b->zip.ent[s->zidx].usize;
            b->total += s->usize;
        }
    }
    int ci = have_cover_id ? man_find(man, nman, cover_id) : -1;
    if (ci >= 0 && !(man[ci].fl & MF_IMAGE)) ci = -1;
    for (int i = 0; ci < 0 && i < nman; ++i) if ((man[i].fl & (MF_COVER | MF_IMAGE)) == (MF_COVER | MF_IMAGE)) ci = i;
    for (int i = 0; ci < 0 && i < nman; ++i) if ((man[i].fl & (MF_COVERISH | MF_IMAGE)) == (MF_COVERISH | MF_IMAGE)) ci = i;
    b->cover = ci >= 0 ? man[ci].zidx : -1;
    if (want_toc) {
        for (int i = 0; i < nman && nav < 0; ++i) if (man[i].fl & MF_NAV) nav = man[i].zidx;
        int ti = have_toc_id ? man_find(man, nman, toc_id) : -1;
        if (ti >= 0) ncx = man[ti].zidx;
        for (int i = 0; i < nman && ncx < 0; ++i) if (man[i].fl & MF_NCX) ncx = man[i].zidx;
    }
    free(man);
    if (want_toc) ep_parse_toc(b, nav, ncx);
}

int ep_open(ep_book_t *b, const char *path, int want_toc) {
    memset(b, 0, sizeof(*b));
    b->cover = -1;
    if (ez_open(&b->zip, path) != 0) return -1;
    char opf[512];
    if (!find_opf(&b->zip, opf, sizeof(opf))) { ep_close(b); return -1; }
    size_t n = 0;
    char *xml = ez_read(&b->zip, ez_find(&b->zip, opf), OPF_CAP, &n);
    if (!xml) { ep_close(b); return -1; }
    parse_opf(b, opf, xml, n, want_toc);
    free(xml);
    if (b->nspine <= 0) { ep_close(b); return -1; }
    ep_spine_t *sp = realloc(b->spine, (size_t)b->nspine * sizeof(ep_spine_t));
    if (sp) b->spine = sp;
    return 0;
}

void ep_close(ep_book_t *b) {
    if (!b) return;
    ez_close(&b->zip);
    free(b->spine);
    free(b->toc);
    memset(b, 0, sizeof(*b));
    b->cover = -1;
}
