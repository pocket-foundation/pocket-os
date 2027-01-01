/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Music and Video in the new Console UI (ui_dots()): what its files share. Each old draw function hands over once at its
 * top; data, buttons and caches stay where they are. media_dots_lib.c the library (tabs, rows, letter strip),
 * media_dots_side.c the tile about the chosen thing, media_dots_wall.c albums, media_dots_play.c both players,
 * media_dots_keys.c their keys, media_dots_list.c Up next and Options, media_dots_sheet.c the sheets behind Options,
 * media_dots_fs.c fullscreen, media_dots_viz.c the visualisers, media_dots_card.c the card and the music list. */
#include "core/dkit.h"
#include "core/kb_form.h"
#include "domains/media/media_browse_priv.h"
#include "domains/media/media_ui.h"

static inline dk_t md_kit(app_ctx_t *ctx, SDL_Renderer *r) { return (dk_t){r, app_font(ctx), app_theme(ctx)}; }

/* ---- pictures (media_dots_pic.c) ---- */
/* The album's cover (lib_idx, or -1: the song that plays), cut square into q with round corners; behind = the colour
 * around it. Without one: a grey plate with a note. */
void md_cover(const dk_t *k, int lib_idx, SDL_Rect q, int rad, SDL_Color behind);
/* A video's poster or last frame, filling q. */
void md_video(const dk_t *k, const char *path, SDL_Rect q, int rad, SDL_Color behind);
void md_plate(const dk_t *k, const char *pic, SDL_Rect q, int rad, SDL_Color behind);   /* grey, with a picture in dots ("plus" too) */
void md_dim(const dk_t *k, SDL_Rect q);          /* not the chosen one: darker (light mode: paler) */
void md_plus(const dk_t *k, int cx, int cy, float p, SDL_Color c);
/* "Playing", "Paused", "Stopped" of the current song or video. */
const char *md_state(int is_music);
void md_pos(int sec, char *b, size_t cap);       /* where it is: "0:00" at the start */
void md_long(int sec, char *b, size_t cap);      /* "27 min", "1 h 12 min" */

/* ---- library ---- */
int  md_rows(void);                              /* rows of a page (Left / Right) */
void md_lib_render(app_ctx_t *ctx, SDL_Renderer *r, browse_view_t *v, const char *const *tabs, int ntabs);
void md_side(const dk_t *k, const browse_view_t *v);
void md_side_video(const dk_t *k, const browse_view_t *v);
void md_wall(const dk_t *k, const browse_view_t *v);
const char *md_hint(const char *h);              /* the tabs name L1 / R1 themselves; Select opens the player */
/* The first visible y of a list whose chosen row stays near the middle, gliding. */
typedef struct { motion_t mo; unsigned key; int init; } md_scroll_t;
int  md_scroll(md_scroll_t *s, unsigned key, int sel, int cnt, int pitch, int view);

/* ---- a piece of a page kept as a picture (media_dots_bake.c) ---- */
/* Draws into dst by copying a kept picture; draw() runs only when key (compared as bytes: clear it first) or the look has
 * changed. ox, oy: what draw() adds to its screen positions. bg: the colour under it; round: over a film, its corners stay see-through. */
enum { MD_TOP = 0, MD_KEYS, MD_HUD_TITLE, MD_HUD_TIME, MD_HUD_HINT, MD_SLOTS };
typedef void (*md_draw_fn)(const dk_t *k, int ox, int oy, const void *key, void *u);
void md_baked(const dk_t *k, int slot, SDL_Rect dst, int round, const void *key, size_t n, md_draw_fn draw, void *u);
void md_bake_shutdown(void);

/* ---- players ---- */
/* A title as large as it fits in w x h, no word cut; big: the largest size. Returns its height. */
int  md_title_fit(const dk_t *k, const char *s, int x, int y, int w, int h, int big, SDL_Color c);
void md_rew(const dk_t *k, int cx, int cy, float p, SDL_Color c);
#include "domains/media/media_pad.h"
/* The time in dots with its line between, in a tile q; rows of dots. */
void md_time(const dk_t *k, SDL_Rect q, const pad_t *p, float tp, float lp, int rows, SDL_Color tile);
/* All that is under the picture: the time (time: its tile) and the key tiles from y 448. */
void md_keys(app_ctx_t *ctx, const dk_t *k, int is_music, int idle, const char *back, SDL_Rect time);
void md_now_render(app_ctx_t *ctx, SDL_Renderer *r, const char *back);
void md_vctl_render(app_ctx_t *ctx, SDL_Renderer *r, const char *back);
void md_idle_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music, int down, const char *back);
const char *md_player_hint(const char *back, int idle, int stop, int away);

/* ---- lists and sheets ---- */
typedef void (*md_row_fn)(const dk_t *k, int i, SDL_Rect q, int foc, int last, void *u);
/* n rows in area, scrolled so that sel shows, whole rows at rest. key: another list when it changes. */
void md_list(const dk_t *k, SDL_Rect area, int row_h, int n, int sel, unsigned key, md_row_fn fn, void *u);
/* A value at the right of a row that Left / Right change: arrows beside it while they do (can_l / can_r: not at the end). */
void md_value(const dk_t *k, SDL_Rect q, const char *v, int foc, int arrows, int can_l, int can_r);
void md_page(const dk_t *k, const char *name);   /* a whole page with its name in dots */
void md_queue_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music, int (*src)(int row), int total, int cur);
const char *md_queue_hint(int is_music);
void md_options(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r);
void md_info(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r);
int  md_info_rows(void);
void media_info_fit(font_ctx_t *f, const char *s, int max_w, int px, char *out, size_t cap);   /* media_info_draw.c */
void md_sleep(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r);
void md_eq(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r);
void md_display(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r);
void md_display_nav(media_sheet_state_t *st, input_action_t act);   /* its two rows of keys are one list here */
const char *md_display_name(int mode);
void md_vsheet(app_ctx_t *ctx, SDL_Renderer *r);
const char *md_sheet_meta(void);                 /* "2 of 9" of the open page, or NULL */
int  media_vq_lib(int idx);                      /* library index of an item of the video list, -1 (media_video.c) */

/* ---- fullscreen ---- */
void md_hud_render(app_ctx_t *ctx, SDL_Renderer *r, int is_music, int show);
/* A visualiser in dots, 64 across (media_dots_viz.c). lv, hold, slow: 40 bands 0..1 (media_viz.c); no background of its own. */
void md_viz(SDL_Renderer *r, SDL_Rect q, int style, double t, const float *lv, const float *hold, const float *slow, float loud, float beat, const theme_t *th);
void md_viz_shutdown(void);

/* ---- the card and the music list (media_dots_card.c) in the Control Center and the in-game menu ---- */
typedef struct {
    int has, playing, video, next, away, list_open, up;   /* next: something comes after; away: a browser plays; up: the service answers */
    int lit, vol;                                         /* lit: the key pressed just now (0 L1, 1 X, 2 R1), -1 */
    const char *title, *sub;
    double frac;                                          /* < 0: no time */
} md_card_t;
void md_card(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect b, const md_card_t *c);
typedef struct { char t[160], s[140], v[16]; int live, off, go, art; } md_qrow_t;   /* art: library index, -1 now, -2 a plate */
typedef struct {
    const char *const *tabs;
    int ntab, tab, n, sel;
    const char *name;                                     /* an open playlist or album, or NULL */
    const char *none, *hint;                              /* nothing in it */
    unsigned key;
    void (*row)(int i, md_qrow_t *w);
} md_quick_t;
void md_quick(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect b, const md_quick_t *q);
int  md_queue_lib(int k);                                 /* a song of the queue in the library: its index, -1 the current one, -2 not there */
