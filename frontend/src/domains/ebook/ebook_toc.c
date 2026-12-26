/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Table of contents: EPUB 3 nav.xhtml (<nav epub:type="toc">) or EPUB 2 NCX
 * (<navPoint>). Entries point at spine items; #fragments are dropped, so a
 * sub-entry opens at the start of its chapter file. */
#include "domains/ebook/ebook_epub.h"
#include "domains/ebook/ebook_xml.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TOC_FILE_CAP (2u * 1024 * 1024)

static int spine_of(const ep_book_t *b, const char *base, const char *href) {
    char path[1024];
    ep_resolve(base, href, path, sizeof(path));
    int z = ez_find(&b->zip, path);
    if (z < 0) return -1;
    for (int i = 0; i < b->nspine; ++i) if (b->spine[i].zidx == z) return i;
    return -1;
}

static void tidy(char *s) {
    size_t w = 0; int sp = 1;
    for (size_t i = 0; s[i]; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (isspace(c)) { if (!sp) s[w++] = ' '; sp = 1; }
        else { s[w++] = (char)c; sp = 0; }
    }
    while (w > 0 && s[w - 1] == ' ') --w;
    s[w] = '\0';
}

static void add(ep_book_t *b, const char *label, int spine, int depth) {
    if (b->ntoc >= EP_MAX_TOC || spine < 0 || !label[0]) return;
    ep_toc_t *t = &b->toc[b->ntoc++];
    snprintf(t->label, sizeof(t->label), "%s", label);
    t->spine = spine;
    t->depth = (unsigned char)(depth < 0 ? 0 : depth > 3 ? 3 : depth);
}

/* Appends decoded text tokens to out until the close tag of `until`. */
static void gather(ex_t *x, const char *until, char *out, size_t cap) {
    size_t o = strlen(out);
    for (ex_kind_t k; (k = ex_next(x)) != EX_EOF;) {
        if (k == EX_CLOSE && ex_is(x, until)) break;
        if (k == EX_TEXT && o + 8 < cap) o += ex_decode(x->text, (size_t)x->text_len, out + o, cap - o);
    }
    tidy(out);
}

static void parse_nav(ep_book_t *b, const char *base, const char *xml, size_t n, int need_toc) {
    ex_t x; ex_init(&x, xml, n);
    int in_nav = 0, ol = 0;
    char v[64], href[512], label[160];
    for (ex_kind_t k; (k = ex_next(&x)) != EX_EOF;) {
        if (!in_nav) {
            if (k == EX_OPEN && ex_is(&x, "nav")) {
                int toc = ex_attr(&x, "type", v, sizeof(v)) && strstr(v, "toc");
                if (toc || !need_toc) { in_nav = 1; ol = 0; }
            }
            continue;
        }
        if (k == EX_CLOSE && ex_is(&x, "nav")) break;
        if (ex_is(&x, "ol")) ol += (k == EX_OPEN) ? 1 : (k == EX_CLOSE) ? -1 : 0;
        else if (k == EX_OPEN && ex_is(&x, "a") && ex_attr(&x, "href", href, sizeof(href))) {
            label[0] = '\0';
            gather(&x, "a", label, sizeof(label));
            add(b, label, spine_of(b, base, href), ol - 1);
        }
    }
}

static void parse_ncx(ep_book_t *b, const char *base, const char *xml, size_t n) {
    ex_t x; ex_init(&x, xml, n);
    int depth = 0, in_label = 0;
    char label[160] = "", src[512];
    for (ex_kind_t k; (k = ex_next(&x)) != EX_EOF;) {
        if (ex_is(&x, "navPoint")) {
            if (k == EX_OPEN) { depth++; label[0] = '\0'; }
            else if (k == EX_CLOSE && depth > 0) depth--;
        } else if (ex_is(&x, "navLabel")) {
            in_label = (k == EX_OPEN);
        } else if (k == EX_OPEN && in_label && ex_is(&x, "text")) {
            label[0] = '\0';
            gather(&x, "text", label, sizeof(label));
        } else if (depth > 0 && (k == EX_OPEN || k == EX_SELF) && ex_is(&x, "content")
                   && ex_attr(&x, "src", src, sizeof(src))) {
            add(b, label, spine_of(b, base, src), depth - 1);
            label[0] = '\0';
        }
    }
}

void ep_parse_toc(ep_book_t *b, int nav_zidx, int ncx_zidx) {
    b->toc = calloc(EP_MAX_TOC, sizeof(ep_toc_t));
    if (!b->toc) return;
    if (nav_zidx >= 0) {
        size_t n = 0;
        char *xml = ez_read(&b->zip, nav_zidx, TOC_FILE_CAP, &n);
        if (xml) {
            const char *base = b->zip.ent[nav_zidx].name;
            parse_nav(b, base, xml, n, 1);
            if (b->ntoc == 0) parse_nav(b, base, xml, n, 0);
            free(xml);
        }
    }
    if (b->ntoc == 0 && ncx_zidx >= 0) {
        size_t n = 0;
        char *xml = ez_read(&b->zip, ncx_zidx, TOC_FILE_CAP, &n);
        if (xml) { parse_ncx(b, b->zip.ent[ncx_zidx].name, xml, n); free(xml); }
    }
    if (b->ntoc == 0) { free(b->toc); b->toc = NULL; return; }
    ep_toc_t *t = realloc(b->toc, (size_t)b->ntoc * sizeof(ep_toc_t));
    if (t) b->toc = t;
}
