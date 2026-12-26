/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Comics and PDFs (docs/ux/02 "Continuous scrolling"): the pages as
 * one continuous strip, no gaps, every page scaled to the strip width. The
 * position is an anchor (page at the screen top, px into it), so pages above
 * may load and change height without moving what is on screen, and heights
 * nobody has seen yet are never needed. Pages are decoded on the page worker
 * (ebook_pages.c), one screen behind to two ahead, within a memory budget.
 * Past 100 % the strip is wider than the screen and pans sideways. Pages are made
 * again when another zoom needs it (a "vector" strip, PDF: for every step, so text
 * stays sharp); the old picture is shown scaled until the new one is there. */

#include <SDL.h>

#define SV_SRC_W     1024                   /* screen width: comic pages are decoded for it up to 100 % ... */
#define SV_SRC_KEEP  1280                   /* ... and a source up to this wide is kept as it is: the drawing scales it */
#define SV_MAX_W     2048                   /* widest decode / render; past it the drawing scales */
#define SV_ZOOMS     15                     /* 50 .. 100 % in steps of 5, then 125, 150, 200, 300 (all the state file holds) */
#define SV_FIT       10                     /* the step for 100 % */
#define SV_ZOOM_TALL 5                      /* first use for a webtoon: 75 % */
#define SV_OFF_MAX   10000                  /* offsets inside a page: 0..9999 of its height */
#define SV_PAGE_PX   (16L * 1024 * 1024)    /* decoded page cap: 48 MB RGB24 */
#define SV_PRELOAD   (64L * 1024 * 1024)    /* no preload while more than this is held */
#define SV_FAIL_H    360                    /* block shown for a page that can't be decoded */

typedef enum { SV_WAIT = 0, SV_SHOWN, SV_BROKEN } sv_state_t;
typedef struct { int page, y, h; sv_state_t st; const unsigned char *rgb; int w, bh; } sv_vis_t;   /* y: screen px of its top */

int  sv_open(int pages, int zoom, int vector);   /* 0 ok */
void sv_close(void);
int  sv_width_px(void);
int  sv_zoom(void);
int  sv_zoom_pct(int idx);
int  sv_raster_w(void);                     /* width a page is to be decoded / rendered for now */
int  sv_pan(int dx);                        /* sideways, wider than the screen only; px really moved */
int  sv_pan_x(void);
void sv_set_zoom(int idx);                  /* keeps the screen centre where it is */
void sv_view(int vh);                       /* viewport height, before anything else in a frame */
void sv_seek(int page, int off);            /* off: 0..9999 of the page height, at the screen top */
void sv_top(int *page, int *off);
int  sv_centre(int *pct, int *tall);        /* page at the screen centre; pct into it; tall: over two screens */
int  sv_scroll(int dy);                     /* px really moved (0: edge, or the page there isn't loaded) */
int  sv_at_end(void);
int  sv_permille(void);
/* i-th page on screen, top to bottom; 0 when there is none. */
int  sv_visible(int i, sv_vis_t *v);
/* Offsets of that page that are on screen, [lo, hi). */
void sv_visible_off(const sv_vis_t *v, uint32_t *lo, uint32_t *hi);
int  sv_wanted(int page, int raster_w);     /* is a decode of that page for that width still of use? */
int  sv_want(void);                         /* next page to decode, -1 none; frees pages out of range */
/* One page to decode / render on the page worker. */
typedef struct {
    int            gen, page;
    int            strip_w;                /* page for this width (comic: at most, PDF: rendered at it) */
    int            full;                   /* result: the picture in its own size, a wider one can't be had */
    unsigned char *rgb;                    /* result: RGB24, w x h, malloc'd; NULL = the page failed */
    int            w, h;
} sv_job_t;
void sv_store(sv_job_t *j);                 /* takes j->rgb */

/* Drawing (ebook_stripdraw.c). sv_row: rows since the strip was opened, so a
 * drawn row keeps its number while scrolling and is only composed once. */
long sv_row(void);
void svd_invalidate(void);
void svd_free(void);
void svd_render(SDL_Renderer *r, int top, int vh, SDL_Color bg, SDL_Color wait);
