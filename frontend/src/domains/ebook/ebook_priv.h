/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Ebook domain internals shared by ebook_screen.c (state, actions),
 * ebook_shelf.c (scan, what each tab lists), ebook_wall.c (tabs, the shelf
 * wall, covers), ebook_now.c (reading now: panel and rows), ebook_about.c
 * (about this book) and ebook_view.c (the reading level). */
#include "core/screen.h"
#include "core/ui.h"
#include <time.h>

#define MAX_BOOKS 256   /* ~180 KB of shelf entries; eb_book_total counts the rest */
#define MAX_BP    512
/* Shelf wall columns: Console UI 4 covers with captions, Modern UI 6 covers over an info strip. */
static inline int eb_cols(void) { return ui_console() ? 4 : 6; }

typedef enum { EB_LVL_SHELF = 0, EB_LVL_READ = 1 } eb_lvl_t;
/* Two tabs (user decision D9, 2026-12-13): "catalogs" returns with OPDS. */
typedef enum { EB_TAB_READING = 0, EB_TAB_SHELF = 1, EB_TAB_COUNT = 2 } eb_tab_t;
/* What renders a shelf entry: the EPUB engine, the page view (comic / PDF),
 * or nothing (demo sample text, or an unsupported file). */
typedef enum { BK_OTHER = 0, BK_EPUB, BK_COMIC, BK_PDF } bk_kind_t;

typedef struct {
    char      title[96];
    char      author[64];
    char      fmt[8];
    char      path[MAX_BP];
    int       cur_page;
    int       total_pages;
    int       sample_idx;
    int       is_epub;    /* real EPUB file: ebook_doc.c engine; progress in permille */
    bk_kind_t kind;       /* EPUB / comic / PDF: progress in permille */
    int       meta_pending;   /* title is the file name until the worker reads the book (ebook_meta.c) */
    int       outside;    /* opened from Files outside the book folders: readable now, never on the shelf */
} book_t;

extern eb_lvl_t eb_lvl;
extern eb_tab_t eb_tab;
extern int      eb_sel, eb_open_idx, eb_warm_paper, eb_book_cnt, eb_book_total;
extern book_t   eb_books[MAX_BOOKS];

/* Shelf scan (ebook_shelf.c). */
void eb_ensure_loaded(void);
void eb_shelf_reset(void);                              /* next eb_ensure_loaded rescans */
int  eb_find_or_add(const char *path, const char *title); /* -1: not found / not readable */
const char *eb_size_name(int size_idx);                 /* "small" .. "extra large" */
int  eb_demo_mode(void);
int  eb_readable(const book_t *b); /* 0: file type has no renderer yet */
/* The books of the open tab: the shelf by title, reading now by the last time read (newest first). */
int  eb_tab_book_indices(int *out_idx, int max_out);
void eb_now_dirty(void);                 /* progress or the list changed: reading now is ordered again */
time_t eb_book_when(int book_idx);       /* last opened, from recent activity; 0 = not known */
int  eb_shelf_count(int reading_only);   /* books the shelf shows (outside ones left out) */
int  eb_has_outside(void);               /* a book opened from outside the book folders is loaded */
extern int eb_open_failed;          /* the open book could not be parsed */
const char *eb_open_reason(void);   /* body copy for the "can't open" state */
bk_kind_t eb_kind_of(const char *path);
/* Titles of books not in the cache yet, read on a worker (ebook_meta.c). */
void eb_meta_start(void);    /* after the scan */
void eb_meta_poll(void);     /* main thread, each frame / input: copies results in, re-sorts at the end */
void eb_meta_cancel(void);   /* rescan */
int  eb_meta_busy(void);

void eb_cycle_font(app_ctx_t *ctx);  /* reader font size pref, with toast */
void eb_step_font(app_ctx_t *ctx, int d, int wrap);
void eb_toggle_paper(app_ctx_t *ctx);

/* EPUB reading view (ebook_read.c) and its Y menu (ebook_menu.c). */
void eb_paper_colors(const theme_t *th, SDL_Color *bg, SDL_Color *fg, SDL_Color *mu);
void eb_read_render(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int top, int bot);
int  eb_menu_is_open(void);
void eb_menu_show(void);
void eb_menu_on_return(app_ctx_t *ctx, domain_id_t from);   /* back from the Music app */
void eb_menu_close(void);
int  eb_page_marked(void);             /* the page on screen has a bookmark */
void eb_toggle_mark(app_ctx_t *ctx);   /* bookmark / unbookmark the page, with toast (X while reading) */
void eb_menu_action(app_ctx_t *ctx, input_action_t act);
void eb_menu_render(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot);

/* Reading-level input for any book kind (ebook_read.c). */
void eb_read_action(app_ctx_t *ctx, book_t *b, input_action_t act);
void eb_read_opened(void);   /* EPUB hint row shows again (each opening) */
/* Comic / PDF page view (ebook_pgview.c). */
void eb_pages_opened(void);
void eb_pages_action(app_ctx_t *ctx, input_action_t act);
void eb_hint_band(app_ctx_t *ctx, SDL_Renderer *r, int bot, const char *const keys[], const char *const labs[], int n);
/* The strip (ebook_stripview.c): input, smooth scrolling, page chip. */
void eb_strip_opened(void);
void eb_strip_action(app_ctx_t *ctx, input_action_t act);
void eb_strip_zoom(int d, int wrap);
void eb_strip_render(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot, int *hints);
void eb_pages_render(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int top, int bot);

void ebook_render(app_ctx_t *ctx, SDL_Renderer *r);

/* Shelf level (ebook_wall.c): tabs, empty states, then the wall or reading now. */
void eb_shelf_render(app_ctx_t *ctx, SDL_Renderer *r);
int  eb_has_author(const book_t *b);     /* a real name, not "comic", "pdf document" or "unknown author" */
int  eb_pct(const book_t *b);            /* 0..100 read */
void eb_book_status(const book_t *b, char *out, size_t cap);   /* "42% read", "finished", "not started" */
/* A book's cover in a w x h box (2:3): the art whole on a mat, or a plain cover that names the book.
 * bar: a book in progress shows how far along the foot of its cover. */
void eb_draw_cover(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int x, int y, int w, int h, int bar);
/* Reading now (ebook_now.c): the focused book in a panel, the books in progress as rows. */
int  eb_now_rows(void);                  /* rows in view (paging) */
void eb_now_render(app_ctx_t *ctx, SDL_Renderer *r, const int *idxs, int cnt, int y);
/* About this book (ebook_about.c): a read-only sheet from Y on the shelf. */
void eb_about_open(const book_t *b, int book_idx);
int  eb_about_is_open(void);
void eb_about_action(input_action_t act);
void eb_about_render(app_ctx_t *ctx, SDL_Renderer *r);
