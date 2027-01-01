/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Search domain internals shared by search_screen.c (state, core/osk, input),
 * search_open.c (open / show in files), search_view.c (rendering, both interfaces) and
 * the index (search_index.h, search_job.h). */
#include "core/screen.h"
#include "domains/search/search_index.h"

#define MAX_QUERY_LEN  48
#define RECENT_Q_MAX   4
#define RES_PAGE_ROWS  8                /* Modern UI; ss_page_rows() follows the interface */
#define SS_TABS        (SK_COUNT + 1)   /* all + one per source */
#define SS_ALL_PER     3                /* hits per source on the "all" tab */
#define SS_MAX_ROWS    (SK_COUNT * (SI_TOP + 2))
#define SS_DEBOUNCE_MS 250

typedef enum { ROW_HEAD = 0, ROW_HIT, ROW_MORE } ss_row_type_t;
typedef struct { int type, kind, idx; } ss_row_t;   /* idx into ss_top[kind].hits */

extern int  ss_osk_open;                  /* core/osk panel up (typing) */
extern int  ss_tab, ss_sel, ss_scroll;     /* results; ss_sel = recent search on the landing */
extern char ss_query[MAX_QUERY_LEN + 1];
extern char ss_recent_q[RECENT_Q_MAX][MAX_QUERY_LEN + 1];
extern si_top_t ss_top[SK_COUNT];          /* results of ss_shown */
extern char ss_shown[MAX_QUERY_LEN + 1];   /* query those results belong to */

/* Tab 0 = all, tab 1 + k = source k (search order: games, music, videos, books, photos, files, settings). */
static inline int ss_tab_kind(int tab) { return tab - 1; }
int  ss_total(void);                        /* matches over every source */
int  ss_rows(ss_row_t out[SS_MAX_ROWS]);    /* rows of the current tab */
void ss_clamp(const ss_row_t *rows, int n);
void ss_tick(void);                         /* per frame: osk text, debounced query, new index -> re-run */
int  ss_recent_count(void);

/* search_open.c */
void ss_open_hit(app_ctx_t *ctx, const si_hit_t *h);
void ss_show_in_files(app_ctx_t *ctx, const si_hit_t *h);
extern int ss_opts_open;                    /* the hit's options sheet (Y) is up */
void ss_opts_show(const si_hit_t *h);
void ss_opts_action(app_ctx_t *ctx, input_action_t act);
int  ss_opts_sel(const char **name);        /* search_open.c: the chosen line and the hit's name */
void ss_opts_render(app_ctx_t *ctx, SDL_Renderer *r);

/* search_view.c */
void search_render(app_ctx_t *ctx, SDL_Renderer *r);
int  ss_page_rows(void);                    /* result rows per page (8 modern, fits 84 px rows in console) */
int  ss_kind_icon(int kind);
void search_dots_render(app_ctx_t *ctx, SDL_Renderer *r);   /* search_dots.c: the new look */
int  ss_dots_page_rows(void);
