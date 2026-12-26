/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_layout.h"
#include "core/draw.h"

#include <stdlib.h>
#include <string.h>

enum { ST_B = 1, ST_I = 2 };

typedef struct { int px, lh, gap, center; } kind_m_t;

static kind_m_t kind_metrics(int kind, const el_metrics_t *m) {
    kind_m_t k = {m->px, m->lh, m->lh / 3, 0};
    int hpx = 0;
    if (kind == EK_H1) hpx = m->px * 145 / 100;
    else if (kind == EK_H2) hpx = m->px * 125 / 100;
    else if (kind == EK_H3) hpx = m->px * 108 / 100;
    if (hpx) { k.px = hpx; k.lh = hpx * 13 / 10; k.gap = m->lh * 2 / 3; }
    if (kind == EK_IMAGE) { k.px = m->px * 3 / 4 < 18 ? 18 : m->px * 3 / 4; k.center = 1; }
    if (kind == EK_RULE) k.center = 1;
    return k;
}

/* Face for a run: headings are Inter SemiBold; body emphasis uses the faces
 * core/font offers (SemiBold for bold, Bold Italic for bold+italic; plain
 * italic has no matching face and keeps the body face). */
static int face(int kind, int st, int serif) {
    int head = kind >= EK_H1 && kind <= EK_H3;
    if ((st & ST_I) && ((st & ST_B) || head)) return FONT_BOLD_ITALIC;
    if (head) return serif ? FONT_SERIF_BOLD : FONT_BOLD;
    if (st & ST_B) return serif ? FONT_SERIF_BOLD : FONT_BOLD;
    if (st & ST_I) return serif ? FONT_SERIF_ITALIC : FONT_ITALIC;
    return serif ? FONT_SERIF : FONT_REGULAR;
}

/* Measures (r == NULL) or draws text[a..b) starting in emphasis *st; control
 * bytes switch the face. Returns the advance width. */
static int run_range(font_ctx_t *f, SDL_Renderer *r, const char *t, uint32_t a, uint32_t b, int x, int y,
                     int px, int kind, int serif, int *st, SDL_Color col) {
    char buf[256];
    int w = 0;
    uint32_t i = a;
    while (i < b) {
        unsigned char c = (unsigned char)t[i];
        if (c < 0x20) {
            if (c == ET_BOLD_ON) *st |= ST_B; else if (c == ET_BOLD_OFF) *st &= ~ST_B;
            else if (c == ET_IT_ON) *st |= ST_I; else if (c == ET_IT_OFF) *st &= ~ST_I;
            ++i;
            continue;
        }
        size_t n = 0;
        while (i < b && (unsigned char)t[i] >= 0x20 && n < sizeof(buf) - 5) {
            buf[n++] = t[i++];
            while (i < b && ((unsigned char)t[i] & 0xC0) == 0x80 && n < sizeof(buf) - 1) buf[n++] = t[i++];
        }
        buf[n] = '\0';
        int fc = face(kind, *st, serif);
        w += r ? font_draw(f, r, buf, x + w, y, px, fc, col) : font_measure(f, buf, px, fc);
    }
    return w;
}

typedef struct {
    el_layout_t *L; const el_metrics_t *m;
    int y, block_first, prev_head;
} pager_t;

static int push_line(pager_t *p, int kind, uint32_t off, uint32_t end, int st) {
    el_layout_t *L = p->L;
    kind_m_t k = kind_metrics(kind, p->m);
    int gap = (p->block_first && p->y > 0 && !p->prev_head) ? k.gap : (p->block_first && p->y > 0) ? k.gap / 3 : 0;
    int need = gap + k.lh;
    if (kind >= EK_H1 && kind <= EK_H3 && p->block_first) need += p->m->lh * 2;   /* keep with next */
    if (L->npg == 0 || (p->y > 0 && p->y + need > p->m->h)) {
        if (L->npg == L->pgcap) {
            int nc = L->pgcap ? L->pgcap * 2 : 32;
            int *np = realloc(L->pg, (size_t)nc * sizeof(int));
            if (!np) return -1;
            L->pg = np; L->pgcap = nc;
        }
        L->pg[L->npg++] = L->n;
        p->y = 0; gap = 0;
    }
    if (L->n == L->cap) {
        int nc = L->cap ? L->cap * 2 : 256;
        el_line_t *nl = realloc(L->ln, (size_t)nc * sizeof(el_line_t));
        if (!nl) return -1;
        L->ln = nl; L->cap = nc;
    }
    p->y += gap;
    L->ln[L->n++] = (el_line_t){off, end, (int16_t)p->y, (uint8_t)kind, (uint8_t)st};
    p->y += k.lh;
    p->block_first = 0;
    return 0;
}

static int utf8_len(unsigned char c) { return c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1; }

/* Code point at t[i] (never read past b); *next = the byte after it. */
static unsigned cp_at(const char *t, uint32_t i, uint32_t b, uint32_t *next) {
    char tmp[5];
    uint32_t n = (uint32_t)utf8_len((unsigned char)t[i]);
    if (n > b - i) n = 1;
    memcpy(tmp, t + i, n);
    tmp[n] = '\0';
    const char *q = tmp;
    unsigned cp = font_utf8_next(&q);
    *next = i + (q > tmp ? (uint32_t)(q - tmp) : 1);
    return cp;
}

/* Lays out one block text[a..b) (no kind byte, no '\n'). */
static int block(pager_t *p, font_ctx_t *f, const char *t, uint32_t a, uint32_t b, int kind) {
    const el_metrics_t *m = p->m;
    kind_m_t k = kind_metrics(kind, m);
    int st = 0, line_st = 0, x = 0, space = 0;
    uint32_t ls = a, last_end = a, i = a;
    p->block_first = 1;
    while (i < b) {
        unsigned char c = (unsigned char)t[i];
        if (c == ET_BR) {
            if (push_line(p, kind, ls, last_end, line_st)) return -1;
            ls = last_end = ++i; line_st = st; x = 0; space = 0;
            continue;
        }
        if (c == ' ') { if (x > 0) space = 1; ++i; continue; }
        uint32_t ws = i;
        unsigned prev = 0;
        while (i < b && t[i] != ' ' && (unsigned char)t[i] != ET_BR) {   /* a word; CJK: one character */
            uint32_t nx;
            if ((unsigned char)t[i] < 0x20) { ++i; continue; }               /* emphasis switch */
            unsigned cp = cp_at(t, i, b, &nx);
            if (prev && font_can_break(prev, cp)) break;
            prev = cp; i = nx;
        }
        int st0 = st, st1 = st;
        int ww = run_range(f, NULL, t, ws, i, 0, 0, k.px, kind, m->serif, &st1, (SDL_Color){0, 0, 0, 0});
        int sw = 0;
        if (space) { int s2 = st0; sw = run_range(f, NULL, " ", 0, 1, 0, 0, k.px, kind, m->serif, &s2, (SDL_Color){0, 0, 0, 0}); }
        if (x > 0 && x + sw + ww > m->w) {
            if (push_line(p, kind, ls, last_end, line_st)) return -1;
            ls = ws; line_st = st0; x = 0; sw = 0;
        }
        if (x == 0 && ww > m->w) {   /* overlong word: break between code points */
            uint32_t j = ws; int cw = 0, cst = st0;
            while (j < i) {
                uint32_t nj = j + (uint32_t)utf8_len((unsigned char)t[j]);
                if (nj > i) nj = i;
                int s2 = cst;
                int gw = run_range(f, NULL, t, j, nj, 0, 0, k.px, kind, m->serif, &s2, (SDL_Color){0, 0, 0, 0});
                if (cw > 0 && cw + gw > m->w) {
                    if (push_line(p, kind, ls, j, line_st)) return -1;
                    ls = j; line_st = cst; cw = 0;
                }
                cw += gw; cst = s2; j = nj;
            }
            ww = cw;
        }
        x += sw + ww; st = st1; last_end = i; space = 0;
    }
    if (last_end > ls || p->block_first) return push_line(p, kind, ls, last_end, line_st);
    return 0;
}

int el_build(el_layout_t *L, font_ctx_t *f, const char *t, size_t len, const el_metrics_t *m) {
    el_free(L);
    pager_t p = {L, m, 0, 0, 0};
    uint32_t i = 0;
    while (i < len) {
        uint32_t e = i;
        while (e < len && t[e] != '\n') ++e;
        int kind = EK_P;
        uint32_t a = i;
        unsigned char c = (unsigned char)t[i];
        if (c >= ET_H1 && c <= ET_IMAGE) { kind = EK_H1 + (c - ET_H1); ++a; }
        if (e > a || kind == EK_RULE) {
            if (block(&p, f, t, a, e, kind)) break;
            p.prev_head = kind >= EK_H1 && kind <= EK_H3;
        }
        i = e + 1;
    }
    if (L->npg == 0) {   /* empty chapter: one blank page */
        L->pg = malloc(sizeof(int));
        if (!L->pg) return -1;
        L->pg[0] = 0; L->npg = 1; L->pgcap = 1;
    }
    return 0;
}

void el_free(el_layout_t *L) {
    free(L->ln);
    free(L->pg);
    memset(L, 0, sizeof(*L));
}

int el_page_of(const el_layout_t *L, uint32_t off) {
    int pg = 0;
    for (int i = 0; i < L->npg; ++i) {
        int li = L->pg[i];
        if (li < L->n && L->ln[li].off <= off) pg = i;
        else break;
    }
    return pg;
}

uint32_t el_page_off(const el_layout_t *L, int page) {
    if (page < 0 || page >= L->npg || L->pg[page] >= L->n) return 0;
    return L->ln[L->pg[page]].off;
}

void el_draw_page(const el_layout_t *L, int page, font_ctx_t *f, SDL_Renderer *r, const char *t,
                  const el_metrics_t *m, int x, int y, SDL_Color ink, SDL_Color muted) {
    if (page < 0 || page >= L->npg) return;
    int last = page + 1 < L->npg ? L->pg[page + 1] : L->n;
    for (int i = L->pg[page]; i < last && i < L->n; ++i) {
        const el_line_t *ln = &L->ln[i];
        kind_m_t k = kind_metrics(ln->kind, m);
        int ly = y + ln->y + (k.lh - k.px) / 2 - k.px / 10;
        if (ln->kind == EK_RULE) {
            draw_rect(r, x + m->w / 2 - 48, y + ln->y + k.lh / 2 - 1, 96, 2, muted);
            continue;
        }
        int st = ln->st, lx = x;
        SDL_Color col = ln->kind == EK_IMAGE ? muted : ink;
        if (k.center) {
            int s2 = st;
            lx = x + (m->w - run_range(f, NULL, t, ln->off, ln->end, 0, 0, k.px, ln->kind, m->serif, &s2, col)) / 2;
        }
        run_range(f, r, t, ln->off, ln->end, lx, ly, k.px, ln->kind, m->serif, &st, col);
    }
}
