/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The building blocks of a page in the new Console UI (ui_dots()): tabs, rows, letter strip, side tile, titles,
 * skyline, key tiles, menus and empty pages, one look for every app. Sizes are those of the approved preview
 * (docs/console-ui-mock.html): tiles with 6 px of air, 20 px corners, content from DK_TOP to DK_BOT, hint bar under it.
 * Text sizes given here are for the standard step; each function scales them (ui_px()). */
#include "core/dots.h"
#include "core/font.h"
#include "core/theme.h"

#define DK_TOP    70   /* under the tabs or the page name */
#define DK_BOT   704   /* where the hint bar begins */
#define DK_R      20   /* corners of a tile */
#define DK_PIC_R  14   /* corners of a picture in it */
#define DK_SIDE  (SDL_Rect){6, 68, 306, 630}    /* the tile about the chosen thing, left */

typedef struct { SDL_Renderer *r; font_ctx_t *f; const theme_t *th; } dk_t;

/* ---- page ---- */
void dk_head(const dk_t *k, const char *name, const char *right);                    /* its name in dots, a note at the right */
void dk_tabs(const dk_t *k, const char *const *names, int n, int sel);              /* words, L1 and R1 at the ends */
/* Short tags in dots ("SNES"); one that starts with '*' is a picture ("*heart"). Scrolls so that sel shows. */
void dk_tags(const dk_t *k, const char *const *tags, int n, int sel);
void dk_bar(const dk_t *k, int x, int y, int w);                                    /* the thin mark under what is chosen */
void dk_tile(const dk_t *k, SDL_Rect q);
/* The letters (or numbers, months) at the right edge, y0..y1, cur on a small plate. Too many: every second one. */
void dk_rail(const dk_t *k, const char *const *names, int n, int cur, int y0, int y1);

/* ---- rows ---- */
typedef struct {
    const char *label, *sub;    /* sub: a quiet second line, or NULL */
    const char *value;          /* at the right; figures and sizes in the typewriter face */
    const char *pic;            /* dots_pic() name, or NULL */
    int go;                     /* it opens something: an arrow */
    int live;                   /* playing now: the small orange bars before the value */
    int danger;                 /* red words */
    int off;                    /* cannot be used now */
    int art_w;                  /* room kept at the left for a picture of the caller's (drawn after the row) */
} dk_row_t;
/* One row; last = nothing comes under it, so no dotted line. Returns the x where its words begin. */
int  dk_row(const dk_t *k, SDL_Rect q, const dk_row_t *row, int foc, int last);
/* Only the plate or the line under it, for a row the caller fills: colours from kb_row_fg() / kb_row_muted(). */
void dk_plate(const dk_t *k, SDL_Rect q, int line_x, int foc, int last);
/* A list with a title in a panel at the bottom of the screen over a veil (menus of a song, a file...). Rows scroll. */
void dk_menu(const dk_t *k, const char *title, const dk_row_t *rows, int n, int sel);
/* "Delete it?" with two keys; danger: the second is red. */
void dk_ask(const dk_t *k, const char *title, const char *body, const char *no, const char *yes, int sel, int danger);

/* ---- words ---- */
/* A big smooth title that takes the largest size that fits in max_lines lines. Returns its height. */
int  dk_title(const dk_t *k, const char *s, int x, int y, int w, int big, int small, int max_lines, SDL_Color c);
/* The same in dots, pitch big down to small. */
int  dk_say(const dk_t *k, const char *s, int x, int y, int w, float big, float small, int max_lines, SDL_Color c);
int  dk_text(const dk_t *k, const char *s, int x, int y, int w, int px, int max_lines, int style, SDL_Color c);   /* returns its height */
/* "Played    5 h 5 min" across w; y = middle. */
void dk_fact(const dk_t *k, int x, int y, int w, const char *name, const char *value);

/* ---- dots ---- */
/* A skyline: v[i] of max, rows dots high, at = the bright one or -1. */
void dk_sky(const dk_t *k, int x, int y, const int *v, int n, int max, int rows, float p, int at);
/* A line of cols x rows dots filled to part (0..1), its last dots live (orange) when live is set. */
void dk_track(const dk_t *k, int x, int y, int cols, int rows, float p, double part, int live);
void dk_art(const dk_t *k, const char *name, int cx, int cy, float p);              /* a big picture, 40 x 24 dots (core/dots_art.c) */
/* A tile that is a button: its letter and what it does; on = lit grey. */
void dk_key(const dk_t *k, SDL_Rect q, const char *key, const char *label, int on);
/* A page with nothing on it yet: big words in dots, a sentence, a picture. Fills q (a tile). */
void dk_empty(const dk_t *k, SDL_Rect q, const char *art, const char *title, const char *body);
