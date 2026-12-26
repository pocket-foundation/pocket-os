/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_marks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char       g_book[512];
static es_mark_t  g_mark[ES_MAX_MARKS];
static int        g_n;

void bm_open(const char *book) {
    g_n = 0;
    snprintf(g_book, sizeof(g_book), "%s", book ? book : "");
    es_state_t *st = malloc(sizeof(*st));
    if (!st) return;
    if (g_book[0] && es_state_load(g_book, st)) {
        g_n = st->nmarks;
        memcpy(g_mark, st->mark, sizeof(es_mark_t) * (size_t)g_n);
    }
    free(st);
}

void bm_close(void) { g_n = 0; g_book[0] = '\0'; }
int  bm_count(void) { return g_n; }
const es_mark_t *bm_get(int i) { return (i >= 0 && i < g_n) ? &g_mark[i] : NULL; }

int bm_at(int ch, uint32_t lo, uint32_t hi) {
    for (int i = 0; i < g_n; ++i)
        if (g_mark[i].ch == ch && g_mark[i].off >= lo && g_mark[i].off < hi) return i;
    return -1;
}

/* Rewrites the marks; the stored position and flags stay as they are. */
static void flush(void) {
    if (!g_book[0]) return;
    es_state_t *st = malloc(sizeof(*st));
    if (!st) return;
    es_state_load(g_book, st);
    st->nmarks = g_n;
    memcpy(st->mark, g_mark, sizeof(es_mark_t) * (size_t)g_n);
    es_state_save(g_book, st);
    free(st);
}

int bm_add(int ch, uint32_t off, int pm, const char *label) {
    if (g_n >= ES_MAX_MARKS) return -1;
    int at = g_n;
    for (int i = 0; i < g_n; ++i)
        if (g_mark[i].ch > ch || (g_mark[i].ch == ch && g_mark[i].off > off)) { at = i; break; }
    memmove(&g_mark[at + 1], &g_mark[at], sizeof(es_mark_t) * (size_t)(g_n - at));
    es_mark_t *m = &g_mark[at];
    m->ch = ch; m->off = off; m->pm = pm;
    snprintf(m->label, sizeof(m->label), "%s", label ? label : "");
    g_n++;
    flush();
    return 0;
}

void bm_remove(int i) {
    if (i < 0 || i >= g_n) return;
    memmove(&g_mark[i], &g_mark[i + 1], sizeof(es_mark_t) * (size_t)(g_n - i - 1));
    g_n--;
    flush();
}
