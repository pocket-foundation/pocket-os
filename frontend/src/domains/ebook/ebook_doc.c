/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_doc.h"
#include "domains/ebook/ebook_store.h"
#include "core/companion.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SAVE_EVERY 5   /* page turns between position saves */

static struct {
    int          open;
    char         path[512];
    ep_book_t    book;
    et_chapter_t text;
    int          loaded;      /* chapter index held in `text`, -1 none */
    el_layout_t  lay;
    el_metrics_t lm;
    int          laid;        /* layout matches `loaded` + `lm` */
    int          ch;          /* target chapter */
    uint32_t     off;         /* first byte of the current page */
    int          page;
    int          to_end;      /* land on the last page after loading */
    int          dir;         /* skip empty chapters in this direction */
    int          turns;
} D = {.loaded = -1};

int ed_is_open(void) { return D.open; }
const ep_book_t *ed_book(void) { return D.open ? &D.book : NULL; }

int ed_open(const char *path) {
    ed_close();
    if (ep_open(&D.book, path, 1) != 0) return -1;
    snprintf(D.path, sizeof(D.path), "%s", path);
    D.open = 1;
    D.loaded = -1;
    int ch = 0, pm = 0; uint32_t off = 0;
    if (es_pos_load(path, &ch, &off, &pm) && ch < D.book.nspine) { D.ch = ch; D.off = off; }
    int web;
    if (companion_place('B', path, es_when(path), &web, &pm) && web < D.book.nspine && web != D.ch) { D.ch = web; D.off = 0; }   /* read on in a browser */
    return 0;
}

int ed_permille(void) {
    if (!D.open || D.book.total == 0) return 0;
    uint64_t before = 0;
    for (int i = 0; i < D.ch && i < D.book.nspine; ++i) before += D.book.spine[i].usize;
    uint64_t cur = D.book.spine[D.ch].usize;
    if (D.loaded == D.ch && D.text.len > 0) {
        uint32_t o = D.off;
        if (D.laid && D.page == D.lay.npg - 1) o = (uint32_t)D.text.len;   /* chapter's last page */
        before += cur * (o > D.text.len ? D.text.len : o) / D.text.len;
    }
    int pm = (int)(before * 1000 / D.book.total);
    return pm > 1000 ? 1000 : pm;
}

void ed_save(void) {
    if (D.open) es_pos_save(D.path, D.ch, D.off, ed_permille());
}

void ed_close(void) {
    if (D.open) ed_save();
    ep_close(&D.book);
    free(D.text.text);
    el_free(&D.lay);
    memset(&D, 0, sizeof(D));
    D.loaded = -1;
}

static void load_chapter(void) {
    free(D.text.text);
    D.text.text = NULL; D.text.len = 0;
    D.laid = 0;
    D.loaded = D.ch;
    size_t n = 0;
    const ep_spine_t *s = &D.book.spine[D.ch];
    char *xhtml = NULL;
    if (s->usize > EP_CHAPTER_CAP) {
        et_notice("This chapter is too large to show", &D.text);
        return;
    }
    xhtml = ez_read(&D.book.zip, s->zidx, EP_CHAPTER_CAP, &n);
    if (!xhtml || et_from_xhtml(xhtml, n, &D.text) != 0) {
        free(D.text.text); D.text.text = NULL; D.text.len = 0;
        et_notice("This chapter can't be read", &D.text);
    }
    free(xhtml);
}

void ed_layout(font_ctx_t *f, const el_metrics_t *m) {
    if (!D.open) return;
    for (int guard = 0; guard < D.book.nspine; ++guard) {
        if (D.loaded != D.ch) load_chapter();
        if (D.text.len > 0 || D.dir == 0) break;
        int nc = D.ch + D.dir;                      /* empty chapter: keep going */
        if (nc < 0 || nc >= D.book.nspine) break;
        D.ch = nc;
    }
    D.dir = 0;
    if (D.laid && memcmp(&D.lm, m, sizeof(*m)) == 0) return;
    D.lm = *m;
    el_build(&D.lay, f, D.text.text ? D.text.text : "", D.text.len, m);
    D.laid = 1;
    if (D.to_end) { D.page = D.lay.npg - 1; D.off = el_page_off(&D.lay, D.page); D.to_end = 0; }
    else { D.page = el_page_of(&D.lay, D.off); D.off = el_page_off(&D.lay, D.page); }
}

void ed_draw(font_ctx_t *f, SDL_Renderer *r, int x, int y, SDL_Color ink, SDL_Color muted) {
    if (!D.open || !D.laid || !D.text.text) return;
    el_draw_page(&D.lay, D.page, f, r, D.text.text, &D.lm, x, y, ink, muted);
}

static void set_chapter(int ch, int to_end, int dir) {
    if (ch < 0 || ch >= D.book.nspine) return;
    D.ch = ch; D.off = 0; D.page = 0; D.to_end = to_end; D.dir = dir;
    ed_save();
}

void ed_page(int dir) {
    if (!D.open || !D.laid) return;
    int np = D.page + dir;
    if (np >= 0 && np < D.lay.npg) {
        D.page = np;
        D.off = el_page_off(&D.lay, np);
        if (++D.turns % SAVE_EVERY == 0) ed_save();
    } else if (dir > 0 && D.ch + 1 < D.book.nspine) {
        set_chapter(D.ch + 1, 0, +1);
    } else if (dir < 0 && D.ch > 0) {
        set_chapter(D.ch - 1, 1, -1);
    }
}

void ed_chapter(int dir) { if (D.open) set_chapter(D.ch + dir, 0, dir); }

void ed_jump(int spine, uint32_t off) {
    if (!D.open || spine < 0 || spine >= D.book.nspine) return;
    D.ch = spine; D.off = off; D.page = 0; D.to_end = 0; D.dir = 0; D.laid = 0;
    ed_save();
}

void ed_page_range(uint32_t *lo, uint32_t *hi) {
    *lo = D.off;
    *hi = (D.laid && D.page + 1 < D.lay.npg) ? el_page_off(&D.lay, D.page + 1) : (uint32_t)D.text.len + 1;
}

/* First words of the current page, control bytes dropped. */
void ed_page_snippet(char *out, size_t cap) {
    size_t o = 0;
    if (cap) out[0] = '\0';
    if (!D.open || !D.text.text || cap < 8) return;
    int sp = 1;
    for (size_t i = D.off; i < D.text.len && o + 5 < cap; ++i) {
        unsigned char c = (unsigned char)D.text.text[i];
        if ((c >= ET_BOLD_ON && c <= ET_IT_OFF) || (c >= ET_H1 && c <= ET_IMAGE)) continue;   /* emphasis / kind */
        if (c < 0x20 || c == ' ') { if (!sp && o) out[o++] = ' '; sp = 1; continue; }
        out[o++] = (char)c; sp = 0;
    }
    while (o > 0 && ((unsigned char)out[o - 1] & 0xC0) == 0x80) --o;   /* never end inside a UTF-8 sequence */
    if (o > 0 && (unsigned char)out[o - 1] >= 0xC0) --o;
    out[o] = '\0';
}
void ed_goto(int spine) { if (D.open) set_chapter(spine, 0, +1); }

int ed_chapter_idx(void) { return D.ch; }
int ed_page_idx(void) { return D.page; }
int ed_page_cnt(void) { return D.laid ? D.lay.npg : 0; }

/* First TOC entry of the current spine item, else the nearest earlier one. */
const char *ed_chapter_title(void) {
    if (!D.open) return NULL;
    const char *t = NULL;
    int best = -1;
    for (int i = 0; i < D.book.ntoc; ++i) {
        int sp = D.book.toc[i].spine;
        if (sp == D.ch) return D.book.toc[i].label;
        if (sp < D.ch && sp > best) { best = sp; t = D.book.toc[i].label; }
    }
    return t;
}
