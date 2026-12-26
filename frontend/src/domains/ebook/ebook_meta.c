/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Shelf titles off the main thread. The scan (ebook_shelf.c) shelves every
 * book at once under its file name; books whose title / author are not in the
 * disk cache yet (es_meta_load) are marked meta_pending and handed here. One
 * worker opens them in shelf order (EPUB OPF, PDF info: eb_book_meta, which
 * also fills the cache), wakes the main loop after each, and the main thread
 * copies each result in on its next frame (eb_meta_poll). When the last one is
 * in, the shelf is sorted by title again with the same book focused and the
 * open book kept open. Cancelled by a rescan; nothing runs once every title is
 * cached. */
#include "domains/ebook/ebook_priv.h"
#include "domains/ebook/ebook_cover.h"
#include "core/wake.h"
#include "folder_scan.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char path[MAX_BP]; char title[96]; char author[64]; int state; } em_item_t;   /* state: 0 queued, 1 done, 2 applied */
typedef struct {
    em_item_t   *it;
    int          n;
    SDL_atomic_t cancel, refs;
    SDL_mutex   *mx;
} em_job_t;

static em_job_t *g_job;

static void job_unref(em_job_t *j) {
    if (SDL_AtomicDecRef(&j->refs)) { if (j->mx) SDL_DestroyMutex(j->mx); free(j->it); free(j); }
}

static int worker(void *arg) {
    em_job_t *j = arg;
    for (int i = 0; i < j->n && !SDL_AtomicGet(&j->cancel); ++i) {
        char t[96] = "", a[64] = "";
        eb_book_meta(j->it[i].path, t, sizeof(t), a, sizeof(a));
        SDL_LockMutex(j->mx);
        snprintf(j->it[i].title, sizeof(j->it[i].title), "%s", t);
        snprintf(j->it[i].author, sizeof(j->it[i].author), "%s", a);
        j->it[i].state = 1;
        SDL_UnlockMutex(j->mx);
        wake_signal();   /* the shelf shows it on the next frame */
    }
    job_unref(j);
    return 0;
}

void eb_meta_cancel(void) {
    if (!g_job) return;
    SDL_AtomicSet(&g_job->cancel, 1);   /* the worker stops after the book it is reading */
    job_unref(g_job);
    g_job = NULL;
}

int eb_meta_busy(void) { return g_job != NULL; }

/* After the scan: queue every book still marked meta_pending. */
void eb_meta_start(void) {
    eb_meta_cancel();
    int n = 0;
    for (int i = 0; i < eb_book_cnt; ++i) n += eb_books[i].meta_pending;
    if (n == 0) return;
    em_job_t *j = calloc(1, sizeof(*j));
    if (j) j->it = calloc((size_t)n, sizeof(*j->it));
    if (j && j->it) j->mx = SDL_CreateMutex();
    if (!j || !j->it || !j->mx) {   /* no memory: the file names stay */
        if (j) { free(j->it); free(j); }
        for (int i = 0; i < eb_book_cnt; ++i) eb_books[i].meta_pending = 0;
        return;
    }
    for (int i = 0; i < eb_book_cnt && j->n < n; ++i)
        if (eb_books[i].meta_pending) snprintf(j->it[j->n++].path, MAX_BP, "%s", eb_books[i].path);
    SDL_AtomicSet(&j->refs, 2);   /* the worker's and ours */
    SDL_Thread *t = SDL_CreateThreadWithStackSize(worker, "reader-meta", 256 * 1024, j);
    if (!t) {
        free(j->it); SDL_DestroyMutex(j->mx); free(j);
        for (int i = 0; i < eb_book_cnt; ++i) eb_books[i].meta_pending = 0;
        return;
    }
    SDL_DetachThread(t);
    g_job = j;
}

static int find_book(const char *path) {
    for (int i = 0; i < eb_book_cnt; ++i) if (!strcmp(eb_books[i].path, path)) return i;
    return -1;
}

static int cmp_book(const void *a, const void *b) {
    const book_t *x = a, *y = b;
    int c = folder_name_cmp(x->title, y->title);   /* the scan's order (ebook_shelf.c) */
    return c ? c : strcmp(x->path, y->path);
}

/* Sort by title again; the focused book stays focused, the open book open. */
static void resort(void) {
    char foc[MAX_BP] = "", open[MAX_BP] = "";
    int idxs[MAX_BOOKS], n = eb_tab_book_indices(idxs, MAX_BOOKS);
    if (eb_sel >= 0 && eb_sel < n) snprintf(foc, sizeof(foc), "%s", eb_books[idxs[eb_sel]].path);
    if (eb_open_idx >= 0 && eb_open_idx < eb_book_cnt) snprintf(open, sizeof(open), "%s", eb_books[eb_open_idx].path);
    qsort(eb_books, (size_t)eb_book_cnt, sizeof(eb_books[0]), cmp_book);
    eb_now_dirty();   /* the books moved */
    if (open[0]) { int o = find_book(open); if (o >= 0) eb_open_idx = o; }
    n = eb_tab_book_indices(idxs, MAX_BOOKS);
    for (int k = 0; foc[0] && k < n; ++k) if (!strcmp(eb_books[idxs[k]].path, foc)) { eb_sel = k; break; }
}

void eb_meta_poll(void) {
    if (!g_job) return;
    int left = 0, changed = 0;   /* changed: titles came in (the sort runs either way: once) */
    SDL_LockMutex(g_job->mx);
    for (int i = 0; i < g_job->n; ++i) {
        em_item_t *e = &g_job->it[i];
        if (e->state == 0) { ++left; continue; }
        if (e->state == 2) continue;
        e->state = 2;
        int b = find_book(e->path);   /* the slot may have been reused (a Files hand-off on a full shelf) */
        if (b < 0 || !eb_books[b].meta_pending) continue;
        eb_books[b].meta_pending = 0;
        if (e->title[0]) snprintf(eb_books[b].title, sizeof(eb_books[b].title), "%s", e->title);
        if (e->author[0]) snprintf(eb_books[b].author, sizeof(eb_books[b].author), "%s", e->author);
        else if (eb_books[b].kind == BK_EPUB) snprintf(eb_books[b].author, sizeof(eb_books[b].author), "Unknown author");
        changed = 1;
    }
    SDL_UnlockMutex(g_job->mx);
    if (left > 0) return;
    eb_meta_cancel();   /* all in: drop the job (the worker has ended or is ending) */
    (void)changed;
    resort();
}
