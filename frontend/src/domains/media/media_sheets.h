/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include <stddef.h>
#include "core/screen.h"

typedef enum {
    MEDIA_SHEET_NONE = 0,
    MEDIA_SHEET_EQ,
    MEDIA_SHEET_DISPLAY,
    MEDIA_SHEET_SLEEP,
    MEDIA_SHEET_OPTIONS,
    MEDIA_SHEET_INFO,      /* read-only facts of the current song / video (media_info.c) */
} media_sheet_kind_t;

typedef struct {
    media_sheet_kind_t kind;
    int                eq_row;       /* 0..2 = bass / mid / treble, 3 = reset to flat */
    int                eq_adjust;    /* 1 after A on a band: Left/Right change it (settings model) */
    int                sleep_sel;    /* 0..3 */
    int                disp_zone;    /* 0=mode, 1=viz style */
    int                disp_sel;     /* 0..3 */
    int                viz_sel;      /* 0..VIZ_COUNT-1 */
    int                opt_sel;      /* options panel row */
    int                from_options; /* sub-panel opened from Options: B returns there */
    int                want_queue;   /* options asked the screen to open the queue */
    int                want_pl;      /* options asked for a playlist panel: 1 add the song, 2 save the queue */
    int                want_viz;     /* options asked for the fullscreen visualiser */
    int                want_vsheet;  /* options asked for a video track sheet: 1 subtitles, 2 audio */
    int                info_top;     /* info sheet: first visible row */
} media_sheet_state_t;

void        media_sheet_open(media_sheet_state_t *st, media_sheet_kind_t kind);
void        media_sheet_on_action(media_sheet_state_t *st, app_ctx_t *ctx, input_action_t act);
void        media_sheet_render(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r);
const char *media_sheet_hint(const media_sheet_state_t *st);

/* Options panel rows (docs/ux/01-media-apps.md §2.2.1 / §3.2.2): the everyday
 * rows, then from media_options_more() on the compact "more options" rows.
 * Music: info, up next, stop, add to playlist, favourite, sleep timer | fullscreen
 * visualiser, display & visualiser, equaliser, crossfade, replaygain, save
 * queue as playlist. Video: info, up next, stop, subtitles, audio track, sleep
 * timer | repeat, speed, aspect. kind: 0 = value, 1 = opens a panel,
 * 2 = destructive, 3 = on / off toggle (val "on" / "off"). */
int         media_options_count(void);
int         media_options_more(void);   /* index of the first "more options" row */
const char *media_option_row(int i, char *val, size_t cap, int *kind);
int         media_option_icon(int i);   /* ICON_* for the row tile (stop draws its own square) */

/* media_info.c: the info sheet (MEDIA_SHEET_INFO). open reads the facts once
 * (song: pocket-musicd INFO; video: async mpv reads that land over a frame or two). */
#define MEDIA_INFO_MAX 28
typedef struct { char label[24]; char val[320]; int mid; } media_info_row_t;   /* mid: ellipsis in the middle (paths) */
void        media_info_open(media_sheet_state_t *st);
int         media_info_rows(const media_info_row_t **rows);   /* rebuilt when a video reply landed */
void        media_info_scroll(media_sheet_state_t *st, int delta);
/* media_info_draw.c */
int         media_info_visible(void);   /* rows that fit in the sheet */
void        media_info_render(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r);

/* media_sheets_draw.c */
void        media_sheet_render_eq(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r);
void        media_sheet_render_list(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r);
void        media_sheet_render_display(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r);

/* Shared flat visualizer renderer (display-window palette) */
void        media_viz_render(SDL_Renderer *r, int x, int y, int w, int h,
                             int style, int playing, const theme_t *th);
