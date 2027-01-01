/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Media domain internal UI state + Keybed renderers shared by media_screen.c
 * (input), media_now.c (Music Now Playing), media_vctl.c (Video Controls),
 * media_fs.c (fullscreen music / video), media_queue.c (up next), media_hud.c
 * (idle) and media_art.c (helpers). */

#include <SDL.h>
#include <stddef.h>
#include "core/kb.h"
#include "core/motion.h"
#include "core/screen.h"
#include "domains/media/media_sheets.h"

/* Music Now Playing has no focus (docs/ux/01-media-apps.md §2.2.1): every
 * action has its own button and the on-screen keys are its legend. */
typedef struct {
    int                 queue_open;
    int                 queue_sel;    /* music: -1 = the "save as playlist" key */
    int                 queue_move;   /* a song is being carried (Y) */
    int                 queue_from;   /* ... from this position */
    Uint32              hud_until;
    int                 vs_from_opt;  /* the open subtitle / audio sheet came from options: closing returns there */
    media_sheet_state_t sheet;
} media_ui_t;

extern media_ui_t g_mui;

/* media_art.c: shared helpers */
void media_fmt_time(int sec, char *buf, size_t cap);   /* 02:14 / 1:02:03 */
void media_fmt_clock(int sec, char *buf, size_t cap);  /* 00:42:17 */
void media_fmt_short(int sec, char *buf, size_t cap);  /* 4:03, "--:--" when unknown */
void media_ruler_labels(int dur, char lab[5][16]);     /* 5 evenly spaced m:ss labels */
unsigned media_seed(const char *s);
void media_cover(SDL_Renderer *r, int x, int y, int sz, unsigned seed, SDL_Color mask_bg);
void media_cover_tex(SDL_Renderer *r, SDL_Texture *tex, int x, int y, int sz, SDL_Color mask_bg);
/* A new sz x sz texture with see-through round corners, for any background: src scaled, or (NULL) the made-up
 * cover of seed. The caller keeps and frees it. */
SDL_Texture *media_round_art(SDL_Renderer *r, SDL_Texture *src, unsigned seed, int sz, int rad);
void media_thumb_blank(SDL_Renderer *r, const theme_t *th, int x, int y, int sz);
void media_appicon(SDL_Renderer *r, const theme_t *th, int app, int px, int x, int y);
/* Flat Keybed empty state (S.empty): track tile + app icon, caption, title,
 * body, one primary focused key (nullable), footer. `top` = tile y. */
void media_empty(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int top, int app,
                 const char *caption, const char *title, const char *body,
                 const char *action, int action_icon, const char *foot);
void media_scrub(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
                 double frac, const char *const *labels, int n_labels);

/* media_list.c: animated list viewport. fn draws one row's content (no
 * background) at (x, y, w, h); text colours from kb_row_fg / kb_row_muted(foc).
 * key: change it when the list's identity changes (tab, folder) so the fill
 * and scroll jump instead of sliding. surface = console row backgrounds. */
typedef void (*media_row_fn)(app_ctx_t *ctx, SDL_Renderer *r, int idx, int x, int y, int w, int h, int foc, void *u);
typedef struct { motion_t fill, scroll; unsigned key; int init; } media_list_mo_t;
typedef struct { int x, y, w, h, row_h, gap, cnt, sel, top, surface; unsigned key; } media_list_t;
void media_list_draw(app_ctx_t *ctx, SDL_Renderer *r, media_list_mo_t *mo, const media_list_t *l,
                     media_row_fn fn, void *u);
void media_row_bg(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int foc);
void media_icon_tile(SDL_Renderer *r, const theme_t *th, int icon, int x, int y, int foc);

/* media_deck.c: the key deck under the stage of both players (Modern ui; the console ui has media_pad.c). Row 1 transport
 * (L2, Left, L1, A, R1, Right, R2), row 2 the item's four switches (Up, Down,
 * F1, F2) with their value. top = its y; the stage ends above it. */
typedef struct { const char *chip, *label, *value; int on, dim; } media_deck_item_t;   /* on: lit; dim: does nothing now */
void media_deck_items(int is_music, media_deck_item_t it[4]);
void media_deck_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music);
/* media_pad.c: the console ui's legend of both players, a picture of the controller across the bottom (no hint
 * bar). idle: nothing is loaded. back: what B does. press: lights the key up for a moment; wait_ms: wakes for it. */
#define MEDIA_PAD_Y 520
#define MEDIA_PAD_H (768 - MEDIA_PAD_Y)
void media_pad_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music, int idle, const char *back);
void media_pad_press(input_action_t act);
int  media_pad_wait_ms(int ms);

/* Renderers */
/* back: what B does here (the console ui shows it on the controller) */
void media_now_render(app_ctx_t *ctx, SDL_Renderer *r, const char *back);
void media_vctl_render(app_ctx_t *ctx, SDL_Renderer *r, const char *back);
void media_hud_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music);   /* media_fs.c */
/* media_queue.c: Up Next (jump, move, remove, save as playlist). */
void media_queue_open(int is_music);
void media_queue_on_action(app_ctx_t *ctx, input_action_t act, int is_music);
const char *media_queue_hint(int is_music);
void media_queue_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music);
void media_idle_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music, const char *back);
/* Title band of the media sheets: its height, and the title with a muted note at the right (NULL none). */
int  media_sheet_title_h(void);
void media_sheet_title(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
                       const char *title, const char *right);

