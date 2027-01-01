/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Read-only text viewer inside Files (files-audit R-07, fs_sheet SHEET_TEXT):
 * files_text.c loads, normalises and scrolls; files_text_draw.c draws the
 * page. It scrolls by the pixel, like comics and PDFs (core/vscroll.h). The file is read once (at most FT_CAP bytes)
 * into one buffer of NUL-terminated lines; rows are wrapped only for what is
 * on screen, nothing is cached per frame and nothing redraws while idle. */
#include "domains/files/files_priv.h"

#define FT_CAP   (1024 * 1024)   /* bytes read: "showing the first 1 mb" above it */
#define FT_CHUNK 2000            /* longer lines are cut into pieces (bounded wrap cost) */
#define FT_ROWS  256             /* rows one piece can wrap to */

typedef struct {
    char  *buf;          /* lines, each NUL-terminated (UTF-8, tabs expanded, CR LF folded) */
    int   *line;         /* offset of each piece in buf */
    int   *lno;          /* the file's line number of each piece (1-based) */
    int    n, cap;       /* pieces */
    int    lines;        /* real lines */
    int    top, sub, off;   /* first row on screen: piece, row inside it, px of it already scrolled out */
    int    trunc;        /* the file is larger than FT_CAP */
    int    latin1;       /* not valid UTF-8: read as Latin-1 */
    int    notext;       /* NUL bytes in the first 4 KB: ask first */
    long long size;
    char   path[MAX_P], name[FS_NAME];
} ft_t;

extern ft_t ft;
int  ft_px(void);                 /* text px at the zoom in use */
int  ft_step(void);               /* line pitch */
void ft_area(int *x, int *y, int *w, int *h);   /* text box, below the "first 1 mb" note */
int  ft_note_h(void);             /* height that note takes, 0 none */
/* Row starts of piece i at the current size: offsets into the piece; returns the count (>= 1). */
int  ft_rows(font_ctx_t *f, int i, int *starts, int max);
void ft_tick(app_ctx_t *ctx);     /* one frame of scrolling */
void ft_draw(app_ctx_t *ctx, SDL_Renderer *r);  /* files_text_draw.c */
void ft_page(app_ctx_t *ctx, SDL_Renderer *r);  /* only the text */
