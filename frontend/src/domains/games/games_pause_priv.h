/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Pause drawer internals shared by games_pause.c (input, hints),
 * games_pause_nav.c (focus map), games_pause_list.c (game rows), games_pause_ui.c
 * (frame, media card) and the sub-views
 * (games_menu_sub.c, games_slots.c). */
#include <SDL.h>
#include "core/kb.h"
#include "core/screen.h"
#include "core/ui.h"

/* The drawer's items, on two pages: the short menu, and "game options" behind
 * it. They are the only things the focus visits; media has its own buttons
 * (domains/media/media_card.c). R_DISC: multi-disc games only; Left / Right pick
 * a disc, A puts it in (retroarch_disk.c). */
enum { R_RESUME = 0, R_SAVE, R_LOAD, R_DISC, R_FF, R_OPTIONS, R_SWITCH, R_RESET, R_QUIT,
       R_AUDIO, R_DISPLAY, R_CHEATS, R_CORE, R_TURBO, R_ACHV, R_DONE, MAIN_LEFT };
#define R_PAGE2 R_AUDIO   /* first item of the options page */

typedef struct { int sel, confirm_row, disc_pick; } gp_state_t;
const gp_state_t *gp_state(void);
int gp_row_on(int row);     /* 0 = not on this page, or the disc row of a one-disc game */
int gp_row_step(int row);   /* Left / Right change its value (disc, fast forward, game volume) */

/* games_pause_nav.c: the focus map. */
void gp_nav_reset(void);                 /* menu opened: resume, nothing remembered */
int  gp_nav_sel(void);
int  gp_nav_page(void);                  /* 1 = game options */
void gp_nav_open(int page);              /* options: first item; back: on "game options" */
int  gp_nav_move(input_action_t act);    /* a d-pad press; 1 = the focus moved */

/* Drawer content box and type per look: modern = the 448 px drawer (x 32,
 * w 408, 18 / 16 px), console = the 520 px Roomy drawer (x 28, w 464, 84 px
 * rows, 28 / 24 / 20 px). top = first row under the header. */
typedef struct {
    int console, x, w, top, bot, row_h, gap, px1, px2, px3, chev;
} gp_lay_t;
gp_lay_t gp_lay(void);

/* Sub-view header: green back chevron, title, optional badge (right). */
void gp_header(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *badge, SDL_Color bc);
/* Value stepper well with left / right chevrons; text in the row's colours. */
void gp_stepper(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h, const char *val, int foc);
/* The stage behind the drawer, both looks: the paused game in a 4:3 frame
 * (live = the display sub-view's "live preview" mark) and the drawer panel. */
void gp_frame(app_ctx_t *ctx, SDL_Renderer *r, int live);
/* One plain help line (wraps only for long sub-view help) under the preview (sub-views). */
void gp_help(app_ctx_t *ctx, SDL_Renderer *r, const char *help);
/* games_pause_list.c: header + the rows of the page shown, both looks. */
void gp_main_list(app_ctx_t *ctx, SDL_Renderer *r, const char *con_tag, const char *game_title);
const char *gp_core_name(void);                     /* "PCSX ReARMed" */
const char *gp_cheats_value(int *accent);   /* drawer value, computed once per drawer open */
int  gp_row_dead(int row);   /* the row leads nowhere now (no saves, no cheats / core options) */
int  gp_opts_changed(void);  /* core options not at their default (games_core_opts.c) */
int  gp_pending(void);       /* drawer just opened: slot stats and the cheat match come next frame */
/* The media card's box under the game picture, and the card on its ground. */
SDL_Rect gp_card_rect(void);
void     gp_card_draw(app_ctx_t *ctx, SDL_Renderer *r, int list_open);
/* games_pause_ui.c: the stage (backdrop, frame, paused game) is baked into a
 * texture once per drawer open and copied per frame; live = drawn each frame
 * (the display sub-view's preview). gp_stage_dirty re-bakes, release frees. */
void gp_stage_dirty(void);
/* Partial frames (games_pause_damage): the stage is baked and current; the
 * drawer's area. */
int      gp_stage_ok(app_ctx_t *ctx);
SDL_Rect gp_drawer_rect(void);
/* Clock and battery above the game picture (drawn by gp_frame); the sig changes with what they show. */
SDL_Rect gp_status_rect(void);
unsigned gp_status_sig(void);

/* The words of a row (games_pause_list.c), for both looks. */
const char *gp_row_title(int row);
int  gp_row_opens(int row);
void gp_row_value(int row, char *v, size_t cap, int *accent);

#include "core/dkit.h"
/* ---- the new look (games_pause_dots.c, games_pause_card_dots.c) ---- */
void gp_dots_release(void);
int  gp_dots_stage_ok(unsigned gen);
SDL_Texture *gp_dots_game(const dk_t *k, unsigned gen);   /* the stopped game as a picture, 564 x 430 */
unsigned gp_stage_gen(void);
void gp_dots_frame(app_ctx_t *ctx, SDL_Renderer *r, unsigned gen, int live);   /* the stopped game in its tile */
void gp_dots_list(app_ctx_t *ctx, SDL_Renderer *r, const char *con_tag, const char *title);
void gp_dots_card(app_ctx_t *ctx, SDL_Renderer *r, int list_open);
void gp_dots_hints(app_ctx_t *ctx, SDL_Renderer *r, const char *hint);
