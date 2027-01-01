/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Covers in the new look: what covers_dots.c (pages) and covers_dots_sheet.c (options, menus, "Cover and name") share. */
#include "domains/games/covers_priv.h"
#include "domains/games/art_fix_priv.h"
#include "domains/games/games_apps_dots.h"

void cov_dots_body(app_ctx_t *ctx, SDL_Renderer *r);
void cov_dots_scroll(int d);
void cov_dots_opts(const dk_t *k);
/* A tile with a picture (or an empty frame), a title, its system and a sentence. */
void cd_side(const dk_t *k, SDL_Rect q, const char *path, int waiting, const char *title, const char *sys, const char *text);

/* covers_opts.c: row i of the options. Returns 0 = heading, 1 = value, 2 = switch (*on), 3 = opens. */
int  cov_opt_row(int i, const char **label, const char **value, const char **help, int *on);
/* covers_sheet.c: the menu that is open. */
typedef struct { const char *title, *sub; const char (*lab)[48], (*val)[40]; int n, y, armed; const art_game_t *g; } cov_menu_t;
void cov_dots_menu(app_ctx_t *ctx, SDL_Renderer *r, const cov_menu_t *m);
void cov_dots_fix(app_ctx_t *ctx, SDL_Renderer *r);
void cov_dots_results(app_ctx_t *ctx, SDL_Renderer *r);
void cov_dots_help(app_ctx_t *ctx, SDL_Renderer *r, const char *const *text, int n);
