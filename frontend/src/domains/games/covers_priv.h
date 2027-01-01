/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Shared by the Covers files: covers_app.c (input), covers_model.c (what the first
 * page says), covers_draw.c (first page),
 * covers_games.c (pictures of the games of a job), covers_fix.c (to fix), covers_opts.c
 * (options) and covers_sheet.c (sheets and questions). */
#include "domains/games/art_priv.h"

enum { CT_MAIN = 0, CT_FIX, CT_OPTS, CT_COUNT };
typedef struct {
    int tab;
    int cur;      /* focused row of the first page */
    int scroll;   /* while a job exists: first visible row, -1 = follow the job */
    int fix, opt; /* focused rows of the other tabs */
    int armed;    /* X was pressed once: the next one stops the job */
} covers_view_t;
extern covers_view_t g_cv;

/* ---- covers_model.c ---- */
typedef enum { CS_LOADING = 0, CS_NONE, CS_IDLE, CS_RUN, CS_HOLD, CS_DONE } cov_state_t;
cov_state_t cov_state(void);
void        cov_done_seen(void);   /* the finished page was read: back to the overview */

typedef enum { CR_GO = 0, CR_LOOK, CR_SYS, CR_JOB, CR_GAME } cov_kind_t;
typedef enum { CW_DONE = 0, CW_NOW, CW_NEXT } cov_when_t;
typedef struct {
    cov_kind_t kind;
    cov_when_t when;            /* CR_JOB */
    int        con;             /* -1 = a system the UI does not know */
    char       folder[24];
    char       label[64], sub[80], val[40];
    int        game;            /* CR_GAME: its number in the job's log */
    int        todo;            /* CR_SYS: A has something to get there */
    double     bar;             /* 0..1, < 0 = none: the sub line shows */
} cov_row_t;
#define COV_ROWS (ART_MAX_SYS + 2)
int cov_rows(cov_row_t *out);        /* COV_ROWS long */
int cov_one(void);                   /* the job is for one system: the rows are its games, newest first */
int cov_now(const cov_row_t *v, int n);   /* the row being worked on */

typedef struct {
    char   lab[48], big[32], sub[64], note[128];
    double p;
    int    nf;
    struct { char k[24], v[32]; } f[3];
} cov_panel_t;
void cov_panel(cov_panel_t *p);
int  cov_to_fix(void);               /* games that wait for the user */
/* Starts a job there (folder NULL = every included system) and shows its page.
 * 1 = started, else a toast said why not. */
int  cov_start(app_ctx_t *ctx, const char *folder, int scope);

/* ---- covers_games.c ---- */
void cov_game_thumb(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int rad, int game);
void cov_games_free(void);
int  cov_cover_path(const char *folder, const char *rel, char *out, size_t cap);   /* 1 = there is one */

/* ---- covers_draw.c ---- */
void cov_main_draw(app_ctx_t *ctx, SDL_Renderer *r);
void cov_main_scroll(int d);         /* Up / Down while a job exists */
void cov_draw_shutdown(void);
SDL_Texture *cov_newest(SDL_Renderer *r, const char **name);   /* the cover that came last, square; NULL = none yet */
/* A square picture box: the file whole on a flat fill, or the system's badge. */
void cov_thumb(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int rad, const char *path, int con);
/* A scrolling list both looks share; row() draws the contents of one row. */
typedef struct { int x, w, top, bot, h, gap; } cov_geo_t;
typedef struct { motion_t scroll; kb_slide_t slide; int first, last, n; } cov_list_t;
typedef void (*cov_row_fn)(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int i, int foc);
/* sel < 0: no focus, `first` is the first row to show. */
void cov_list(app_ctx_t *ctx, SDL_Renderer *r, cov_list_t *l, const cov_geo_t *g, int n, int sel, int first, cov_row_fn row);

/* ---- covers_fix.c ---- */
void cov_fix_draw(app_ctx_t *ctx, SDL_Renderer *r);
void cov_fix_action(app_ctx_t *ctx, input_action_t act);

/* ---- covers_opts.c ---- */
void        cov_opts_draw(app_ctx_t *ctx, SDL_Renderer *r);
void        cov_opts_action(app_ctx_t *ctx, input_action_t act);
const char *cov_opts_hint(void);

/* ---- covers_sheet.c ---- */
typedef enum { CH_NONE = 0, CH_SYS, CH_FIX, CH_ASK_DETAILS, CH_ASK_REPLACE, CH_HELP } cov_sheet_t;
void        cov_sheet_sys(const char *folder);
void        cov_sheet_fix(const art_game_t *g);
void        cov_sheet_ask(cov_sheet_t s, const char *folder);   /* a question, or CH_HELP */
cov_sheet_t cov_sheet_shown(void);
void        cov_sheet_close(void);
void        cov_sheet_action(app_ctx_t *ctx, input_action_t act);
void        cov_sheet_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *cov_sheet_hint(void);
void        cov_sheet_poll(app_ctx_t *ctx);   /* answers of delete / use all */
