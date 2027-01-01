/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What the pages of Games share in the new look (ui_dots()): system names in dots, whole covers baked once per size, the
 * marks on them, names that are cut where they differ, and what was played of each system. Drawn with core/dkit.h. */
#include "core/dkit.h"
#include "core/types.h"
#include "domains/games/games_opts.h"
#include "domains/games/games_wall.h"

/* ---- systems (games_dots.c) ---- */
const char *gd_tag(int tab_con);   /* "SNES", at most four letters; a tab that is no system: "" */
void gd_tag_big(const dk_t *k, const char *tag, int x, int y, float p, SDL_Color ink);   /* with the dots that are out */
/* A box for a game without a cover: its system's name, as large as fits. */
void gd_tag_box(SDL_Renderer *r, const theme_t *th, SDL_Rect q, int rad, int con);

/* ---- covers (games_dots_cover.c) ---- */
typedef enum { GD_NONE = 0, GD_WAIT, GD_COVER } gd_state_t;   /* it has none; not known or not read yet; there */
/* Its size in a box; its system's usual shape while it is not known. ask: the card may be read. */
gd_state_t gd_size(SDL_Renderer *r, const game_rom_t *rom, int bw, int bh, int ask, int *w, int *h);
/* The cover whole in box; *at = where. dim: one that is not chosen. ground: the colour around its corners. Nothing is
 * drawn unless it is there. */
gd_state_t gd_cover(const dk_t *k, const game_rom_t *rom, SDL_Rect box, int rad, int dim, SDL_Color ground, SDL_Rect *at);
/* The same on its way from box `small`, dimmed, to box `big` (f 0..1). */
gd_state_t gd_cover_grow(const dk_t *k, const game_rom_t *rom, SDL_Rect small, SDL_Rect big, int rad, SDL_Color ground, float f, SDL_Rect *at);
SDL_Color gd_dim(const theme_t *th);   /* laid over what is not chosen */
void gd_covers_free(void);

/* ---- words ---- */
/* A name next to one that begins the same: where it differs ("Disc 2"), else "". */
void gd_tail(const wall_ref_t *refs, int n, int i, char *out, size_t cap);
/* The name in one line of w; too long: its beginning, "...", and tail. */
void gd_line(font_ctx_t *f, const char *name, const char *tail, int px, int style, int w, char *out, size_t cap);
/* The same for a title of up to `lines` lines that may shrink to px. */
void gd_lines(font_ctx_t *f, const char *name, const char *tail, int px, int w, int lines, char *out, size_t cap);

/* ---- marks ---- */
/* Saved spot, favorite, finished: small, from rx to the left on a row, or on tiles of their own over a picture. Returns
 * the x they begin at. */
int gd_marks_row(const dk_t *k, const game_rom_t *rom, int rx, int cy, SDL_Color c);
void gd_marks_pic(const dk_t *k, const game_rom_t *rom, int rx, int y, int foc, int fav, int chosen);   /* chosen: its heart comes and goes dot by dot */

/* ---- letters ---- */
typedef struct { const char *name[28]; int count[28], n; } gd_letters_t;
const gd_letters_t *gd_letters(const wall_ref_t *refs, int n, int sel, int *cur);   /* n = 0: not in the order of the letters */
void gd_jump(const dk_t *k, SDL_Rect q, const wall_ref_t *refs, int n, int sel);    /* the letter just jumped to, large */

/* ---- numbers (games_dots_sum.c), worked out when play time, history or the library changed ---- */
#define GD_BEST 8
typedef struct { int games, played, nbest; short best[GD_BEST]; long long last; } gd_sum_t;   /* best: last played first */
const gd_sum_t *gd_sum(int con);
long long gd_secs(const game_rom_t *rom);   /* counted play time */

/* ---- pages ---- */
int  gd_wall_cols(int tab);
int  gd_rows_page(void);
int  gd_wall_damage(SDL_Rect *out);   /* while only the chosen cover changes */
void gd_wall_render(app_ctx_t *ctx, SDL_Renderer *r, int tab, const wall_ref_t *refs, int n, int sel, int rest);
void gd_tags(const dk_t *k, int tab);        /* the systems in dots, L1 and R1 at the ends */
void gd_side(const dk_t *k, const game_rom_t *rom, const char *tail, int name_sys, int rest);   /* the tile about the chosen game */
void gd_big_render(const dk_t *k, int tab, const wall_ref_t *refs, int n, int sel, int rest);
void gd_shelf_render(app_ctx_t *ctx, SDL_Renderer *r, int tab, int rest);
int  gd_shelf_move(input_action_t act, int tab);   /* the tab under the cursor then */
const char *gd_shelf_meta(int tab);

/* The Y menu: three columns that keep their places. */
typedef struct { const char *label, *pic; char sub[64]; int go; } gd_row_t;   /* go: it opens a page */
typedef struct { const char *head, *none; gd_row_t row[6]; int n; } gd_col_t;   /* n = 0: none says what to choose first */
void gd_menu(const dk_t *k, const gd_col_t col[3], int x, int y, const char *foot);
/* The quiet words in the hint bar: where in the list, where on the shelf. */
const char *gd_meta(int tab, int sel, int n);
