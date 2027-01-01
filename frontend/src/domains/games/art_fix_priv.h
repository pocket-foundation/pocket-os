/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Fix sheet + search (docs/ux/scraper.md §8, §9): art_fix.c (input, commands),
 * art_fix_draw.c (drawing). */
#include "domains/games/art_priv.h"

enum { FX_SHEET = 0, FX_OSK_SEARCH, FX_OSK_NAME, FX_RESULTS = 20 };
enum { R_USE = 0, R_SEARCH, R_NAME, R_REGET, R_REMOVE, R_SKIP, R_ROWS };
enum { RS_LOADING = 0, RS_LIST, RS_EMPTY, RS_OFFLINE, RS_WAIT, RS_CLOCK };

#define FX_MAX_CAND 60

typedef struct {
    char name[160];
    char regions[48];
    char tags[64];
    int  same;
} cand_t;

typedef struct {
    int        open, mode, sel;
    int        direct;            /* opened for the search alone */
    art_game_t g;
    char       query[96];
    cand_t     cand[FX_MAX_CAND];
    int        ncand, total, rsel, rstate;
    int        rtop;              /* first visible result (edge scrolling) */
    char       wait_msg[96];
    int        wait_tag;          /* edit command we wait for */
    int        wait_kind;         /* R_* / FX_RESULTS: which toast */
    Uint32     moved;             /* result focus change (preview after 500 ms) */
    int        pv_for;            /* candidate the preview is for, -1 none */
    int        pv_state;          /* 0 none, 1 loading, 2 shown, 3 not shown: pv_note says why */
    char       pv_note[64];
    char       pv_path[512];
    int        pv_seq;
} fix_t;
extern fix_t g_fx;

int  fix_rows(int *ids);
const char *fix_row_text(int id);
const char *fix_no_result(const char **head);   /* why a search shows no list, and what to do */
void fix_render_sheet(app_ctx_t *ctx, SDL_Renderer *r);
void fix_render_results(app_ctx_t *ctx, SDL_Renderer *r);
/* console ui versions (art_fix_big.c) */
void fix_render_sheet_big(app_ctx_t *ctx, SDL_Renderer *r);
void fix_render_results_big(app_ctx_t *ctx, SDL_Renderer *r);
