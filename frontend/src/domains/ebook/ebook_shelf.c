/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The shelf: scans $POCKET_BOOKS_ROOT, $POCKET_FILES_ROOT/Books (and, outside
 * snapshot mode, ~/Books and ~/Ebooks) plus one level of subfolders, keeps
 * one entry per file (st_dev / st_ino: on the exFAT card "books" and "Books"
 * are the same folder), takes the first MAX_BOOKS by file name and sorts the
 * shelf by title (natural order). eb_book_total counts every book found, so
 * the shelf can say "showing N of M". Only readable kinds are shelved.
 * Titles come from the disk cache; a book not cached yet is shelved under its
 * file name and read by the worker in ebook_meta.c, so the first open of a
 * large library shows the shelf at once. */
#include "domains/ebook/ebook_priv.h"
#include "domains/ebook/ebook_cover.h"
#include "domains/ebook/ebook_pages.h"
#include "domains/ebook/ebook_store.h"
#include "core/home_data.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/recents.h"
#include "folder_scan.h"

#include <ctype.h>
#include <dirent.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define SCAN_CAP 4096   /* candidates looked at; more are only counted */

book_t eb_books[MAX_BOOKS];
int    eb_book_cnt = 0;
int    eb_book_total = 0;
static int eb_loaded = 0;

static void add_book(const char *title, const char *author, const char *fmt,
                     const char *path, int cur, int tot, int sidx) {
    if (eb_book_cnt >= MAX_BOOKS) return;
    book_t *b = &eb_books[eb_book_cnt++];
    snprintf(b->title, sizeof(b->title), "%.95s", title);
    snprintf(b->author, sizeof(b->author), "%.63s", author);
    snprintf(b->fmt, sizeof(b->fmt), "%.7s", fmt);
    snprintf(b->path, sizeof(b->path), "%.511s", path ? path : "");
    b->cur_page = cur; b->total_pages = tot;
    b->sample_idx = sidx;
    b->is_epub = 0;
    b->outside = 0;   /* slots are reused: eb_find_or_add sets it after */
    b->kind = BK_OTHER;
    b->meta_pending = 0;
}

bk_kind_t eb_kind_of(const char *path) {
    const char *e = path ? strrchr(path, '.') : NULL;
    if (e && !strcasecmp(e, ".epub")) return BK_EPUB;
    pd_kind_t k = pd_kind_of(path);
    return k == PD_COMIC ? BK_COMIC : k == PD_PDF ? BK_PDF : BK_OTHER;
}

/* Shelf entry for a readable file: EPUB / PDF title and author from the book
 * (cached), comics by file name; saved progress in permille. later: not in the
 * cache -> the file name now, meta_pending for the worker; else read here. */
static void add_file(const char *path, int later) {
    bk_kind_t kind = eb_kind_of(path);
    if (kind == BK_OTHER) return;
    const char *base = strrchr(path, '/'), *ext;
    base = base ? base + 1 : path;
    ext = strrchr(base, '.');
    char stem[96], fmt[8] = "FILE", title[96] = "", author[64] = "";
    size_t sl = ext ? (size_t)(ext - base) : strlen(base);
    snprintf(stem, sizeof(stem), "%.*s", (int)(sl < sizeof(stem) ? sl : sizeof(stem) - 1), base);
    if (ext && ext[1]) { snprintf(fmt, sizeof(fmt), "%.7s", ext + 1); for (char *c = fmt; *c; ++c) *c = (char)toupper((unsigned char)*c); }
    int pend = 0;
    if (kind != BK_COMIC) {
        if (!later) eb_book_meta(path, title, sizeof(title), author, sizeof(author));
        else if (!es_meta_load(path, title, sizeof(title), author, sizeof(author))) { pend = 1; title[0] = author[0] = '\0'; }
    }
    if (!title[0]) snprintf(title, sizeof(title), "%s", stem);
    int ch = 0, pm = 0; uint32_t off = 0;
    int seen = es_pos_load(path, &ch, &off, &pm);
    const char *who = author[0] ? author : kind == BK_COMIC ? "Comic" : kind == BK_PDF ? "PDF document" : pend ? "" : "Unknown author";
    add_book(title, who, kind == BK_EPUB ? "EPUB" : fmt, path, seen ? (pm > 0 ? pm : 1) : 0, 1000, 0);
    if (eb_book_cnt <= 0) return;
    eb_books[eb_book_cnt - 1].kind = kind;
    eb_books[eb_book_cnt - 1].is_epub = kind == BK_EPUB;
    eb_books[eb_book_cnt - 1].meta_pending = pend;
}

/* ---- scan: candidates (path + file identity), deduped, first MAX_BOOKS by name ---- */
typedef struct { char *path; const char *name; dev_t dev; ino_t ino; } cand_t;
static cand_t *g_c;
static int     g_nc, g_cap;

static void cand_add(const char *path, const struct stat *st) {
    eb_book_total++;
    if (g_nc >= SCAN_CAP) return;
    if (g_nc == g_cap) {
        int nc = g_cap ? g_cap * 2 : 64;
        cand_t *g = realloc(g_c, (size_t)nc * sizeof(*g));
        if (!g) return;
        g_c = g; g_cap = nc;
    }
    char *p = strdup(path);
    if (!p) return;
    const char *b = strrchr(p, '/');
    g_c[g_nc++] = (cand_t){p, b ? b + 1 : p, st->st_dev, st->st_ino};
}

static int seen_file(const struct stat *st) {
    for (int i = 0; i < g_nc; ++i) if (g_c[i].dev == st->st_dev && g_c[i].ino == st->st_ino) return 1;
    return 0;
}

static void scan_dir(const char *dir, int depth) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        int book = eb_kind_of(de->d_name) != BK_OTHER;
        if (!book && depth > 0) continue;   /* one level of subfolders */
        char path[1024];
        if (snprintf(path, sizeof(path), "%s/%s", dir, de->d_name) >= (int)sizeof(path)) continue;
        struct stat st;
        if (stat(path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { if (depth == 0) scan_dir(path, 1); continue; }
        if (!book || !S_ISREG(st.st_mode) || strlen(path) >= MAX_BP || seen_file(&st)) continue;
        cand_add(path, &st);
    }
    closedir(d);
}

static int cmp_cand(const void *a, const void *b) {
    return folder_name_cmp(((const cand_t *)a)->name, ((const cand_t *)b)->name);
}

static int cmp_book(const void *a, const void *b) {
    const book_t *x = a, *y = b;
    int c = folder_name_cmp(x->title, y->title);
    return c ? c : strcmp(x->path, y->path);
}

/* Roots already scanned (a root reachable by two names is scanned once). */
static struct { dev_t dev; ino_t ino; } g_root[6];
static int g_nroot;

static void scan_root(const char *dir) {
    struct stat st;
    if (!dir || !dir[0] || stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) return;
    for (int i = 0; i < g_nroot; ++i) if (g_root[i].dev == st.st_dev && g_root[i].ino == st.st_ino) return;
    if (g_nroot < 6) { g_root[g_nroot].dev = st.st_dev; g_root[g_nroot].ino = st.st_ino; g_nroot++; }
    scan_dir(dir, 0);
}

/* Page images, chapters and covers are multi-MB buffers freed again soon;
 * glibc's sliding mmap threshold would park them in the heap and RSS would
 * ratchet up (measured: 103 MB vs 47 MB peak on a large manga page). A fixed
 * 1 MB threshold hands every big buffer back to the kernel on free. */
static void tune_malloc(void) {
#ifdef __GLIBC__
    mallopt(M_MMAP_THRESHOLD, 1024 * 1024);
#endif
}

void eb_shelf_reset(void) { eb_meta_cancel(); eb_loaded = eb_book_cnt = eb_book_total = 0; eb_now_dirty(); }

void eb_ensure_loaded(void) {
    if (eb_loaded) { eb_meta_poll(); return; }
    eb_loaded = 1;
    tune_malloc();
    eb_warm_paper = prefs_get()->reader_paper;
    g_nc = g_nroot = 0; eb_book_total = eb_book_cnt = 0;
    char p[1024];
    scan_root(getenv("POCKET_BOOKS_ROOT"));
    const char *froot = getenv("POCKET_FILES_ROOT");
    if (froot && froot[0]) { snprintf(p, sizeof(p), "%s/Books", froot); scan_root(p); }
    const char *home = getenv("HOME");
    if (home && home[0] && !dev_snapshot_active()) {   /* host fallback roots */
        snprintf(p, sizeof(p), "%s/Books", home); scan_root(p);
        snprintf(p, sizeof(p), "%s/Ebooks", home); scan_root(p);
    }
    qsort(g_c, (size_t)g_nc, sizeof(*g_c), cmp_cand);
    for (int i = 0; i < g_nc; ++i) {
        if (eb_book_cnt < MAX_BOOKS) add_file(g_c[i].path, 1);
        free(g_c[i].path);
    }
    free(g_c); g_c = NULL; g_nc = g_cap = 0;
    qsort(eb_books, (size_t)eb_book_cnt, sizeof(eb_books[0]), cmp_book);
    if (eb_book_total < eb_book_cnt) eb_book_total = eb_book_cnt;
    home_fact_set(HOME_BOOKS, eb_book_total);
    eb_now_dirty();
    eb_meta_start();   /* titles not cached yet: read on a worker, the shelf is up meanwhile */
    const char *demo = getenv("POCKET_DEMO");
    if (eb_book_cnt == 0 && demo && demo[0] && strcmp(demo, "0") != 0) {
        add_book("Pocket Field Guide", "H. Vance", "EPUB", "", 118, 280, 0);
        add_book("Designing Handheld UI", "M. Solis", "PDF", "", 44, 160, 1);
        add_book("Typography in Motion", "K. Sato", "EPUB", "", 62, 210, 2);
        add_book("Northern Stars Atlas", "E. Lind", "PDF", "", 0, 240, 3);
        add_book("Letters on Simplicity", "A. Moreau", "EPUB", "", 0, 192, 0);
        add_book("Systems & Craft", "R. Patel", "EPUB", "", 0, 310, 1);
        eb_book_total = eb_book_cnt;
    }
}

/* Reading now, newest first: the time comes from recent activity (by path);
 * books it does not know follow in shelf order. Worked out when something
 * changed (eb_now_dirty, or recent activity itself), not per frame. */
static int      g_now[MAX_BOOKS], g_now_n, g_now_ok;
static time_t   g_when[MAX_BOOKS];
static unsigned g_now_rev;

void eb_now_dirty(void) { g_now_ok = 0; }

static int cmp_now(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    if (g_when[x] != g_when[y]) return g_when[x] > g_when[y] ? -1 : 1;
    return x - y;
}

static void now_build(void) {
    int n = 0;
    const recent_item_t *it = recents_list(&n);
    g_now_n = 0;
    for (int i = 0; i < eb_book_cnt; ++i) {
        g_when[i] = 0;
        if (eb_books[i].outside) continue;
        for (int k = 0; k < n; ++k)
            if ((it[k].cat == REC_BOOK || it[k].cat == REC_COMIC) && !strcmp(it[k].path, eb_books[i].path)) { g_when[i] = it[k].ts; break; }
        if (eb_books[i].cur_page > 0) g_now[g_now_n++] = i;
    }
    qsort(g_now, (size_t)g_now_n, sizeof(g_now[0]), cmp_now);
    g_now_ok = 1; g_now_rev = recents_rev();
}

time_t eb_book_when(int i) {
    if (!g_now_ok || g_now_rev != recents_rev()) now_build();
    return (i >= 0 && i < eb_book_cnt) ? g_when[i] : 0;
}

int eb_tab_book_indices(int *out_idx, int max_out) {
    int n = 0;
    if (eb_tab == EB_TAB_READING) {
        if (!g_now_ok || g_now_rev != recents_rev()) now_build();
        for (int i = 0; i < g_now_n && n < max_out; ++i) out_idx[n++] = g_now[i];
        return n;
    }
    for (int i = 0; i < eb_book_cnt && n < max_out; ++i) {
        if (eb_books[i].outside) continue;
        out_idx[n++] = i;
    }
    return n;
}

int eb_shelf_count(int reading_only) {
    int n = 0;
    for (int i = 0; i < eb_book_cnt; ++i) n += !eb_books[i].outside && (!reading_only || eb_books[i].cur_page > 0);
    return n;
}

int eb_has_outside(void) {
    for (int i = 0; i < eb_book_cnt; ++i) if (eb_books[i].outside) return 1;
    return 0;
}

/* Shelf index of a Files / Search hand-off: same path (or same file), else
 * same title; a readable file not on the shelf is added (the last slot when
 * full). -1: not found, or a kind the reader can't open (never shelved). */
int eb_find_or_add(const char *path, const char *title) {
    struct stat ps;
    int have_ps = path[0] && stat(path, &ps) == 0;
    for (int i = 0; i < eb_book_cnt; ++i) {
        struct stat bs;
        if (path[0] && eb_books[i].path[0] && (!strcmp(eb_books[i].path, path) ||
            (have_ps && stat(eb_books[i].path, &bs) == 0 && bs.st_dev == ps.st_dev && bs.st_ino == ps.st_ino))) return i;
        if (!path[0] && title[0] && !strcasecmp(eb_books[i].title, title)) return i;
    }
    if (!path[0] || !have_ps || eb_kind_of(path) == BK_OTHER) return -1;
    if (eb_book_cnt >= MAX_BOOKS) eb_book_cnt = MAX_BOOKS - 1;
    else eb_book_total++;
    add_file(path, 0);   /* one book, opened now: its title right away */
    eb_books[eb_book_cnt - 1].outside = 1;   /* not in a book folder: read it, never shelve it */
    eb_now_dirty();
    return eb_book_cnt - 1;
}
