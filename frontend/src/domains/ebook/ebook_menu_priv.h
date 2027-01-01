/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Reader menu internals shared by ebook_menu.c (main rows), ebook_menu_toc.c
 * (contents) and ebook_menu_list.c (bookmarks and search results). */
#include "core/screen.h"

#include <stdint.h>

#define EM_ROW_H 60   /* Modern UI row / footer; Console UI uses the metrics below */
#define EM_FOOT  64
int em_row_h(void);   /* row height: 60, console row_h_sm */
int em_pitch(void);   /* row pitch: 60, console row_h_sm + 8 */
int em_foot(void);    /* footer band: 64, console 84 */
int em_px(int role);  /* 0 label, 1 value, 2 meta: 20 / 18 / 16, console primary / secondary / meta */
/* Row backgrounds for nvis rows from list_y; sel_i = focused row within them
 * (-1 none). Modern UI draws only the focus row; Console UI draws every row on
 * surface and a focus fill that glides (MO_FOCUS). Draw text after it with
 * kb_row_fg() / kb_row_muted(). */
void em_rows_bg(app_ctx_t *ctx, SDL_Renderer *r, int rx, int rw, int list_y, int nvis, int sel_i);

typedef enum { MV_MAIN = 0, MV_MARKS, MV_HITS, MV_OSK, MV_TOC } em_view_t;

void em_set_view(em_view_t v);
/* Overlay panel with a title; returns the list top and visible row count. */
void em_panel(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot, const char *title, const char *sub,
              int *x, int *w, int *list_y, int *vis, int *panel_bot);
void em_footer(app_ctx_t *ctx, SDL_Renderer *r, int x, int w, int panel_bot, const char *hints, const char *meta);
/* Keeps sel visible in a window of vis rows. */
void em_scroll(int sel, int vis, int *scroll);

/* Current position of the open book (EPUB or page document). */
void em_cur_pos(int *ch, uint32_t *lo, uint32_t *hi, int *pm);
void em_jump(int ch, uint32_t off);
int  em_mark_here(void);   /* bookmark on the page (comic / PDF: anywhere on screen), -1 none */

/* Contents (ebook_menu_toc.c): entry count, entry being read (-1 none). */
int  em_toc_n(void);
int  em_toc_cur(void);
void em_toc_get(int i, const char **label, int *target, int *depth);   /* label, chapter or page it opens, how deep */
const char *em_chapter_label(int ch);   /* name of the chapter an EPUB part belongs to, or NULL */
void eb_toc_enter(void);
void eb_toc_action(app_ctx_t *ctx, input_action_t act);
void eb_toc_render(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot);

void eb_marks_enter(void);
void eb_marks_action(app_ctx_t *ctx, input_action_t act);
void eb_marks_render(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot);
void eb_hits_enter(void);
void eb_hits_action(app_ctx_t *ctx, input_action_t act);
void eb_hits_render(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot);
/* Search query keyboard (core/osk): submit starts the search worker. */
void eb_query_open(void);
void eb_query_action(app_ctx_t *ctx, input_action_t act);
void eb_query_render(app_ctx_t *ctx, SDL_Renderer *r, int bot);
