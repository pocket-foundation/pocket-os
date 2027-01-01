/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The reader in the new look (ui_dots()), on the kit in core/dkit.h: ebook_dots.c (reading now, shelf),
 * ebook_dots_about.c (covers, about a book), ebook_dots_read.c (a page and its line), ebook_dots_menu.c (menu,
 * contents, bookmarks, find). State and keys stay in the files of the classic look, which branch here once. */
#include "core/dkit.h"
#include "domains/ebook/ebook_priv.h"

static inline dk_t ebd_kit(app_ctx_t *ctx, SDL_Renderer *r) { return (dk_t){r, app_font(ctx), app_theme(ctx)}; }

/* A book's cover filling q, its corners rounded into `around`; dim: one of several, not the chosen one. */
void ebd_cover(const dk_t *k, const book_t *b, SDL_Rect q, int rad, SDL_Color around, int dim);
/* How far it is read, as a block of dots; pm of 1000. */
void ebd_field(const dk_t *k, int x, int y, int cols, int rows, float p, int pm);
int  ebd_pm(const book_t *b);
void ebd_kind(const book_t *b, char *out, size_t cap);              /* "EPUB" */
void ebd_when(int book_idx, char *out, size_t cap);                 /* "read 2h ago", "" when it is not known */

void ebd_shelf(app_ctx_t *ctx, SDL_Renderer *r);                    /* both tabs, their empty pages */
#define EBD_STRIP 5                                                 /* books in the row under reading now */
/* About a book as a page: rows of a name and a value, the cover beside them. */
typedef struct { const char *label, *value; int lines; } ebd_fact_t;   /* lines: it may take so many */
void ebd_about(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, const ebd_fact_t *f, int n);

/* The reading level. ebd_opened() when a book opens; ebd_line_on(): its line still shows (hints = no key pressed yet). */
void ebd_opened(void);
int  ebd_line_on(int hints);
void ebd_page(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int hints);           /* a page of an EPUB */
void ebd_strip_line(app_ctx_t *ctx, SDL_Renderer *r);                                 /* title and place over a comic / PDF */
void ebd_flag(const dk_t *k, SDL_Color c);                                            /* the page has a bookmark */
void ebd_cant(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *why);
void ebd_hints(app_ctx_t *ctx, SDL_Renderer *r, const char *hints, const char *meta);  /* the hint bar of a full screen page */

/* The menu of the open book and its lists, full pages. */
void ebd_menu(app_ctx_t *ctx, SDL_Renderer *r, const dk_row_t *rows, int n, int sel, const char *hints);
int  ebd_list_tab(input_action_t act);      /* L1 / R1 in a list: 1 = it was one of them */
void ebd_toc(app_ctx_t *ctx, SDL_Renderer *r, int sel);
void ebd_marks(app_ctx_t *ctx, SDL_Renderer *r, int sel);
void ebd_hits(app_ctx_t *ctx, SDL_Renderer *r, int sel);
int  ebd_found_here(void);                  /* the search results belong to the open book */
void ebd_found_note(void);                  /* a search of it starts */
