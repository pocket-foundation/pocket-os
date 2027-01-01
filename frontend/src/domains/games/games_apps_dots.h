/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* What the apps inside Games and the menus of a running game share in the new look (core/dkit.h): the page, its own
 * hint bar while a game is loaded, a system's tag, pictures in a tile. */
#include "core/dkit.h"
#include "core/kb.h"
#include "core/screen.h"
#include "core/ui.h"
#include "domains/games/games_library.h"
#include "domains/games/games_ui.h"

typedef struct { SDL_Color ink, mut, off; } gd_ink_t;   /* the inks on a plate that is chosen, or not */

dk_t gd_kit(app_ctx_t *ctx, SDL_Renderer *r);
gd_ink_t gd_ink(const dk_t *k, int foc);
void gd_page(const dk_t *k);                       /* the plain background, down to the hint bar */
/* The hint bar as the shell draws it: a running game has none of its own. meta may be NULL. */
void gd_hints(app_ctx_t *ctx, SDL_Renderer *r, const char *hint, const char *meta);
SDL_Rect gd_hints_rect(void);
/* "SNES Super Nintendo", at most w wide, cy = its middle; more: a word after it, or NULL. */
void gd_system(const dk_t *k, int con, int x, int cy, int w, float p, SDL_Color tag, SDL_Color name, const char *more);
int  gd_con(const char *tag);                      /* the system with that tag, -1 = none */
/* A word on a small dark plate over a picture ("Paused"); live: in orange. */
void gd_word(const dk_t *k, const char *word, int x, int y, int live);
/* A picture fills q (its edges give way), src NULL = all of it; around: the colour outside its corners. */
void gd_fill(const dk_t *k, SDL_Texture *t, const SDL_Rect *src, SDL_Rect q, int rad, SDL_Color around);
/* The picture stands whole in the middle of q; returns where. */
SDL_Rect gd_fit(const dk_t *k, SDL_Texture *t, const SDL_Rect *src, SDL_Rect q, int rad, SDL_Color around);
void gd_dim_box(const dk_t *k, SDL_Rect q);            /* not the chosen one: stepped back */
/* A game's cover in q: whole, or its system's tag while there is none. fill: it fills q (small pictures in rows). */
void gd_app_cover(const dk_t *k, const game_rom_t *rom, SDL_Rect q, int rad, SDL_Color mat, SDL_Color around, int fill);
/* Rows of a list: which is the first shown, so that sel stays in sight. */
int  gd_first(int sel, int n, int vis);
/* A dot of one colour: d wide, round (not a texture of its own per size and place). */
void gd_dots(const dk_t *k, int x, int y, int cols, int rows, int from, int to, float p, float size, SDL_Color c);
void gd_center(const dk_t *k, const char *s, int cx, int cy, int w, int px, int style, SDL_Color c);
void gd_right(const dk_t *k, const char *s, int rx, int cy, int px, int style, SDL_Color c);
/* "Just now", "12 min ago", "3 h ago", "Yesterday", "5 days ago", "12 Dec"; "" without a clock. */
void gd_ago(long long t, char *out, size_t cap);
void gd_plus(const dk_t *k, int cx, int cy, float p, SDL_Color c);
/* The page's name in the menu's column of a running game; returns the y of the first row. */
int  gd_side_head(const dk_t *k, const char *name, const char *note);
/* Three dots, lit or out, and "On" / "Off"; returns the x where that begins. */
int  gd_switch(const dk_t *k, int on, int rx, int cy, int foc);
void gd_help(const dk_t *k, const char *s);        /* the quiet sentence under a list, two lines at most */
void gd_choice(const dk_t *k, SDL_Rect q, const char *label, int foc);   /* a key with a word in its middle */
