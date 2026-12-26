/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_find.h"
#include "core/wake.h"
#include "domains/ebook/ebook_text.h"

#include <SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static SDL_Thread *g_thr;
static SDL_mutex  *g_mx;
static SDL_atomic_t g_stop;
static const ep_book_t *g_book;
static char        g_q[SR_QUERY];
static size_t      g_qn;
static sr_hit_t   *g_hits;
static int         g_nhits, g_done, g_total, g_capped, g_running;

static int fold(unsigned char c) { return (c == '\n' || c == ET_BR) ? ' ' : tolower(c); }
static int skip(unsigned char c) { return c >= ET_BOLD_ON && c <= ET_IT_OFF; }

/* Length of the match of g_q at t[i] (in text bytes), 0 when none. */
static size_t match_at(const char *t, size_t n, size_t i) {
    size_t k = 0, j = i;
    while (k < g_qn) {
        while (j < n && skip((unsigned char)t[j])) ++j;
        if (j >= n || fold((unsigned char)t[j]) != fold((unsigned char)g_q[k])) return 0;
        ++j; ++k;
    }
    return j - i;
}

static void snippet(const char *t, size_t n, size_t at, char *out, size_t cap) {
    size_t a = at > 36 ? at - 36 : 0, b = at + 72 < n ? at + 72 : n, o = 0;
    while (a > 0 && a < n && ((unsigned char)t[a] & 0xC0) == 0x80) --a;
    int cut = a > 0;
    for (size_t i = at; i > a; --i) if (t[i - 1] == '\n') { a = i; cut = 0; break; }   /* stay in the block */
    int sp = 1;
    if (cut) { memcpy(out, "\xE2\x80\xA6", 3); o = 3; }
    for (size_t i = a; i < b && o + 8 < cap; ++i) {
        unsigned char c = (unsigned char)t[i];
        if (c == '\n' && i > at) break;
        if ((c >= ET_BOLD_ON && c <= ET_IT_OFF) || (c >= ET_H1 && c <= ET_IMAGE)) continue;   /* emphasis / kind */
        if (c < 0x20 || c == ' ') { if (!sp) out[o++] = ' '; sp = 1; continue; }
        out[o++] = (char)c; sp = 0;
    }
    while (o > 0 && ((unsigned char)out[o - 1] & 0xC0) == 0x80) --o;
    if (o > 0 && (unsigned char)out[o - 1] >= 0xC0) --o;
    out[o] = '\0';
}

static void scan(int ch, const char *t, size_t n) {
    for (size_t i = 0; i < n && !SDL_AtomicGet(&g_stop); ++i) {
        size_t m = match_at(t, n, i);
        if (!m) continue;
        SDL_LockMutex(g_mx);
        if (g_nhits >= SR_MAX_HITS) { g_capped = 1; SDL_UnlockMutex(g_mx); SDL_AtomicSet(&g_stop, 1); return; }
        sr_hit_t *h = &g_hits[g_nhits];
        h->ch = ch; h->off = (uint32_t)i;
        snippet(t, n, i, h->snip, sizeof(h->snip));
        g_nhits++;
        SDL_UnlockMutex(g_mx);
        i += m - 1;
    }
}

static int thread_main(void *arg) {
    (void)arg;
    for (int ch = 0; ch < g_book->nspine && !SDL_AtomicGet(&g_stop); ++ch) {
        const ep_spine_t *s = &g_book->spine[ch];
        size_t n = 0;
        char *x = s->usize <= EP_CHAPTER_CAP ? ez_read(&g_book->zip, s->zidx, EP_CHAPTER_CAP, &n) : NULL;
        et_chapter_t c = {0};
        if (x && et_from_xhtml(x, n, &c) == 0 && c.text) scan(ch, c.text, c.len);
        free(c.text);
        free(x);
        SDL_LockMutex(g_mx);
        g_done = ch + 1;
        SDL_UnlockMutex(g_mx);
        wake_ui();
    }
    SDL_LockMutex(g_mx);
    g_running = 0;
    SDL_UnlockMutex(g_mx);
    wake_ui();
    return 0;
}

void sr_cancel(void) {
    if (g_thr) {
        SDL_AtomicSet(&g_stop, 1);
        SDL_WaitThread(g_thr, NULL);
        g_thr = NULL;
    }
    g_running = 0;
}

int sr_start(const ep_book_t *b, const char *query) {
    sr_cancel();
    if (!g_mx) g_mx = SDL_CreateMutex();
    if (!g_hits) g_hits = malloc(sizeof(sr_hit_t) * SR_MAX_HITS);
    g_nhits = g_done = g_capped = 0;
    snprintf(g_q, sizeof(g_q), "%s", query ? query : "");
    g_qn = strlen(g_q);
    while (g_qn > 0 && g_q[g_qn - 1] == ' ') g_q[--g_qn] = '\0';
    if (!g_mx || !g_hits || !b || g_qn == 0) return -1;
    g_book = b;
    g_total = b->nspine;
    SDL_AtomicSet(&g_stop, 0);
    g_running = 1;
    g_thr = SDL_CreateThreadWithStackSize(thread_main, "reader-search", 256 * 1024, NULL);
    if (!g_thr) { g_running = 0; return -1; }
    return 0;
}

int sr_running(void) {
    if (!g_mx) return 0;
    SDL_LockMutex(g_mx);
    int r = g_running;
    SDL_UnlockMutex(g_mx);
    return r;
}

void sr_progress(int *done, int *total, int *capped) {
    if (!g_mx) { *done = *total = *capped = 0; return; }
    SDL_LockMutex(g_mx);
    *done = g_done; *total = g_total; *capped = g_capped;
    SDL_UnlockMutex(g_mx);
}

int sr_count(void) {
    if (!g_mx) return 0;
    SDL_LockMutex(g_mx);
    int n = g_nhits;
    SDL_UnlockMutex(g_mx);
    return n;
}

/* Hits below sr_count() are complete and never rewritten while a search runs. */
const sr_hit_t *sr_hit(int i) { return (g_hits && i >= 0 && i < sr_count()) ? &g_hits[i] : NULL; }
const char *sr_query(void) { return g_q; }
