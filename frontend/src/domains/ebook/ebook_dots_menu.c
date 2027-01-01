/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The menu of an open book in the new look and its lists: contents (with a column for each chapter, as tall as it is
 * long), bookmarks and find, one page each with L1 / R1 between them. Rows at the left, a tile about the chosen one at
 * the right. Cursors and actions: ebook_menu.c, ebook_menu_toc.c, ebook_menu_list.c. */
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_doc.h"
#include "domains/ebook/ebook_find.h"
#include "domains/ebook/ebook_marks.h"
#include "domains/ebook/ebook_menu_priv.h"
#include "domains/ebook/ebook_pages.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/types.h"

#include <stdio.h>
#include <string.h>

#define SIDE_X 646
#define SIDE_W 372

static const book_t *book(void) { return eb_open_idx >= 0 && eb_open_idx < eb_book_cnt ? &eb_books[eb_open_idx] : NULL; }

void ebd_menu(app_ctx_t *ctx, SDL_Renderer *r, const dk_row_t *rows, int n, int sel, const char *hints) {
    dk_t k = ebd_kit(ctx, r);
    const book_t *b = book();
    int rh = ui_px(66), step, ch, pm;
    uint32_t lo, hi;
    draw_rect(r, 0, 0, SCREEN_W, DK_BOT, k.th->bg);
    dk_head(&k, "Menu", NULL);
    if (n > 0 && rh + 3 > 614 / n) rh = 614 / n - 3;
    step = rh + 3;
    for (int i = 0; i < n; ++i) dk_row(&k, (SDL_Rect){12, 84 + i * step, 622, rh}, &rows[i], i == sel, i == n - 1);
    if (b) {
        char s[128];
        em_cur_pos(&ch, &lo, &hi, &pm);
        snprintf(s, sizeof(s), "%s%s%d%% read", eb_has_author(b) ? b->author : "", eb_has_author(b) ? ", " : "", pm / 10);
        dk_tile(&k, (SDL_Rect){SIDE_X, 84, SIDE_W, 345});
        ebd_cover(&k, b, (SDL_Rect){722, 96, 220, 320}, 12, k.th->surface, 0);
        dk_tile(&k, (SDL_Rect){SIDE_X, 435, SIDE_W, 263});
        int y = 456 + dk_title(&k, b->title, 668, 456, 330, 38, 26, 4, k.th->text) + 12;
        dk_text(&k, s, 668, y, 330, 20, 2, FONT_MEDIUM, k.th->muted);
    }
    ebd_hints(ctx, r, hints, NULL);
}

/* ---- the lists ---- */

enum { T_TOC, T_MARKS, T_FIND };
static const char *const T_NAME[3] = {"Contents", "Bookmarks", "Find"};
static const em_view_t   T_VIEW[3] = {MV_TOC, MV_MARKS, MV_HITS};
static char g_found[MAX_BP];   /* the book the results are from */

int  ebd_found_here(void) { const book_t *b = book(); return b && sr_query()[0] && !strcmp(g_found, b->path); }
void ebd_found_note(void) { const book_t *b = book(); snprintf(g_found, sizeof(g_found), "%s", b ? b->path : ""); }

/* The lists this book has: a comic has no contents, and pictures cannot be searched. */
static int lists(int out[3]) {
    int n = 0;
    if (!(pd_is_open() && pd_kind() == PD_COMIC)) out[n++] = T_TOC;
    out[n++] = T_MARKS;
    if (!pd_is_open()) out[n++] = T_FIND;
    return n;
}

static int g_at;   /* the list on screen */

int ebd_list_tab(input_action_t act) {
    int l[3], n = lists(l), i = 0;
    if (act != ACT_L1 && act != ACT_R1) return 0;
    while (i < n - 1 && l[i] != g_at) ++i;
    g_at = l[(i + (act == ACT_R1 ? 1 : n - 1)) % n];
    sr_cancel();   /* a search still running stops, as with B */
    if (g_at == T_TOC) eb_toc_enter();
    if (g_at == T_MARKS) eb_marks_enter();
    em_set_view(T_VIEW[g_at]);
    return 1;
}

static void tabs(const dk_t *k, int at) {
    const char *names[3];
    int l[3], n = lists(l), sel = 0;
    g_at = at;
    for (int i = 0; i < n; ++i) { names[i] = T_NAME[l[i]]; if (l[i] == at) sel = i; }
    draw_rect(k->r, 0, 0, SCREEN_W, DK_BOT, k->th->bg);
    if (n > 1) dk_tabs(k, names, n, sel); else dk_head(k, names[0], NULL);
}

typedef void (*row_fn)(int i, dk_row_t *row, char *buf, size_t cap);

static void list(const dk_t *k, int n, int sel, int *scroll, row_fn fill) {
    int rh = ui_px(62), step = rh + 3, vis = (DK_BOT - 6 - 76 + 3) / step;
    char buf[64];
    ui_scroll_follow(scroll, sel, vis, n);
    for (int i = *scroll; i < n && i < *scroll + vis; ++i) {
        dk_row_t row = {0};
        fill(i, &row, buf, sizeof(buf));
        dk_row(k, (SDL_Rect){12, 76 + (i - *scroll) * step, 622, rh}, &row, i == sel, i == n - 1 || i == *scroll + vis - 1);
    }
}

static const char *count(int sel, int n) {
    static char m[24];
    if (n <= 0) return NULL;
    snprintf(m, sizeof(m), "%d of %d", sel + 1, n);
    return m;
}

/* Where a chapter begins, in parts of 1000 of the book. */
static int chapter_pm(int ch) {
    const ep_book_t *b = ed_book();
    uint64_t before = 0;
    for (int i = 0; b && i < ch && i < b->nspine; ++i) before += b->spine[i].usize;
    return b && b->total ? (int)(before * 1000 / b->total) : 0;
}

/* ---- contents ---- */

#define COLS 48                                      /* columns of the skyline at most: the chapters around the chosen one */
static int g_pm[EP_MAX_TOC + 1];                     /* where each entry begins; worked out when the list opens */
static int g_pm_n, g_here;

static void toc_measure(int n) {
    static char for_book[MAX_BP];
    const book_t *b = book();
    g_here = em_toc_cur();
    if (g_pm_n == n && b && !strcmp(for_book, b->path)) return;
    snprintf(for_book, sizeof(for_book), "%s", b ? b->path : "");
    g_pm_n = n;
    for (int i = 0; i < n && i < EP_MAX_TOC; ++i) {
        const char *l; int t, d;
        em_toc_get(i, &l, &t, &d);
        g_pm[i] = pd_is_open() ? (pd_pages() > 0 ? t * 1000 / pd_pages() : 0) : chapter_pm(t);
    }
}

static void toc_row(int i, dk_row_t *row, char *buf, size_t cap) {
    int t, d;
    em_toc_get(i, &row->label, &t, &d);
    if (d > 0) row->art_w = (d > 6 ? 6 : d) * 28 - 8;   /* a part of a chapter stands further in */
    if (i == g_here) snprintf(buf, cap, "Reading");
    else if (pd_is_open()) snprintf(buf, cap, "page %d", t + 1);
    else snprintf(buf, cap, "%d%%", g_pm[i] / 10);
    row->value = buf;
}

static void skyline(const dk_t *k, int n, int sel) {
    int v[COLS], cols = n > COLS ? COLS : n, from = sel - cols / 2, max = 1;
    if (from > n - cols) from = n - cols;
    if (from < 0) from = 0;
    for (int i = 0; i < cols; ++i) {
        int j = from + i, end = j + 1 < n ? g_pm[j + 1] : 1000;
        v[i] = end - g_pm[j] > 1 ? end - g_pm[j] : 1;
        if (v[i] > max) max = v[i];
    }
    float p = 340.0f / (float)cols;
    if (p > 24.4f) p = 24.4f;
    int rows = (int)(415.0f / p), hi = (int)((float)rows * p), y = 110 + 415 - hi;
    dk_sky(k, 832 - (int)((float)cols * p / 2), y, v, cols, max, rows, p, sel - from);
}

void ebd_toc(app_ctx_t *ctx, SDL_Renderer *r, int sel) {
    dk_t k = ebd_kit(ctx, r);
    static int scroll;
    int n = em_toc_n();
    if (n > EP_MAX_TOC) n = EP_MAX_TOC;
    tabs(&k, T_TOC);
    if (n == 0) dk_empty(&k, (SDL_Rect){6, 70, 1012, 628}, "books", "No contents", "This book has no list of its chapters.");
    else {
        toc_measure(n);
        list(&k, n, sel, &scroll, toc_row);
        dk_tile(&k, (SDL_Rect){SIDE_X, 76, SIDE_W, 622});
        if (n > 1) skyline(&k, n, sel);
        const char *l = ""; int t, d;
        char s[160];
        if (g_here >= 0) em_toc_get(g_here, &l, &t, &d);
        snprintf(s, sizeof(s), g_here >= 0 ? "As tall as it is long. You are in %.80s" : "As tall as it is long", l);
        int y = 548 + dk_text(&k, "A column for each chapter", 668, 548, 330, 20, 2, FONT_SEMIBOLD, k.th->text) + 6;
        dk_text(&k, s, 668, y, 330, 20, (690 - y) / (ui_px(20) * 132 / 100), FONT_MEDIUM, k.th->muted);
    }
    ebd_hints(ctx, r, n > 0 ? "[A] Go there  [B] Back" : "[B] Back", count(sel, n));
}

/* ---- bookmarks, find ---- */

/* The tile about a place in the book: how far in, as a number and as dots, and the words there. */
static void place(const dk_t *k, int pm, const char *words, const char *chap) {
    char s[16];
    dk_tile(k, (SDL_Rect){SIDE_X, 76, SIDE_W, 622});
    snprintf(s, sizeof(s), "%d%%", pm / 10);
    dots_text(k->r, s, 668, 100, 7, k->th->text, DOTS_LEFT);
    ebd_field(k, 664, 190, 17, 7, 20, pm);
    int y = 350 + dk_text(k, words, 668, 350, 330, 22, 7, FONT_SEMIBOLD, k->th->text) + 12;
    if (chap) dk_text(k, chap, 668, y, 330, 19, 2, FONT_MEDIUM, k->th->muted);
}

static void mark_row(int i, dk_row_t *row, char *buf, size_t cap) {
    const es_mark_t *m = bm_get(i);
    row->label = m->label;
    row->sub = pd_is_open() ? NULL : em_chapter_label(m->ch);
    snprintf(buf, cap, "%d%%", m->pm / 10);
    row->value = buf;
}

void ebd_marks(app_ctx_t *ctx, SDL_Renderer *r, int sel) {
    dk_t k = ebd_kit(ctx, r);
    static int scroll;
    int n = bm_count();
    tabs(&k, T_MARKS);
    if (n == 0) dk_empty(&k, (SDL_Rect){6, 70, 1012, 628}, "flag", "No bookmarks yet", "Press X while you read, and the page is kept here.");
    else {
        const es_mark_t *m = bm_get(sel < n ? sel : n - 1);
        list(&k, n, sel, &scroll, mark_row);
        place(&k, m->pm, m->label, pd_is_open() ? NULL : em_chapter_label(m->ch));
    }
    ebd_hints(ctx, r, n > 0 ? "[A] Go there  [X] Remove  [B] Back" : "[B] Back", count(sel, n));
}

static const char *hit_chapter(const sr_hit_t *h) {
    static char buf[24];
    const char *c = em_chapter_label(h->ch);
    if (c) return c;
    snprintf(buf, sizeof(buf), "Part %d", h->ch + 1);
    return buf;
}

static void hit_row(int i, dk_row_t *row, char *buf, size_t cap) {
    const sr_hit_t *h = sr_hit(i);
    (void)buf; (void)cap;
    row->label = h ? h->snip : "";
    row->sub = h ? hit_chapter(h) : NULL;
}

void ebd_hits(app_ctx_t *ctx, SDL_Renderer *r, int sel) {
    dk_t k = ebd_kit(ctx, r);
    static int scroll;
    SDL_Rect q = {6, 70, 1012, 628};
    int here = ebd_found_here(), n = here ? sr_count() : 0, run = here && sr_running(), done, total, capped;
    char s[128];
    tabs(&k, T_FIND);
    sr_progress(&done, &total, &capped);
    if (!here) dk_empty(&k, q, "search", "Find a word", "Every place it stands in the book is listed here.");
    else if (n == 0) {
        if (run) snprintf(s, sizeof(s), "Part %d of %d of the book.", done, total);
        else snprintf(s, sizeof(s), "\xE2\x80\x9C%s\xE2\x80\x9D is not in this book.", sr_query());
        dk_empty(&k, q, "search", run ? "Searching" : "Not found", s);
    } else {
        const sr_hit_t *h = sr_hit(sel < n ? sel : n - 1);
        list(&k, n, sel, &scroll, hit_row);
        place(&k, chapter_pm(h->ch), h->snip, hit_chapter(h));
        if (run) snprintf(s, sizeof(s), "Searching, %d of %d", done, total);
        else snprintf(s, sizeof(s), "%d%s place%s with \xE2\x80\x9C%s\xE2\x80\x9D", n, capped ? "+" : "", n == 1 ? "" : "s", sr_query());
        dk_text(&k, s, 668, 640, 330, 18, 2, FONT_MEDIUM, k.th->muted);
    }
    ebd_hints(ctx, r, run ? (n > 0 ? "[A] Go there  [B] Stop" : "[B] Stop") : n > 0 ? "[A] Go there  [B] Back" : "[A] Type a word  [B] Back", count(sel, n));
}
