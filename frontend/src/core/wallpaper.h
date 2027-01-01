/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Wallpapers: the picture behind the lock screen, and behind Console ui's
 * screens (docs/ux/lock-wallpaper.md).
 *
 * prefs lock_wall: WALL_NONE (never chosen: shows hills), 1..WALL_ID_MAX
 * (PNGs drawn by scripts/gen-wallpapers.py, /usr/share/pocketos/wallpapers),
 * WALL_PLAIN (dark, no picture) or WALL_CUSTOM: the user's picture, cropped once
 * to 1024x768 when it was set and kept as <prefs dir>/lock-wallpaper.bmp
 * (2.3 MB), so the lock screen reads one ready image and never decodes a photo.
 *
 * Who does what (domains cannot include each other or the shell):
 *   core/wall_list.c            names, collections, last used, daily change
 *   core/wallpaper.c            files and pixels
 *   settings (settings_wall*.c) the picker; asks for the full-size look
 *   photos / files              hand a picture to the editor
 *   shell (lock_wall.c)         the full-size look and the crop editor over any
 *                               screen, and the lock screen's texture
 * Nothing here runs unless one of them calls it. */
#include <SDL.h>
#include <stddef.h>
#include <stdint.h>
#include "core/types.h"

#define WALL_NONE     0
#define WALL_STOCK_N  118
#define WALL_ID_MAX   120   /* the highest number of a stock picture; the two below are not stock */
#define WALL_CONSOLE  80    /* "orbits": what the first start puts behind Console UI */
#define WALL_CUSTOM   100
#define WALL_PLAIN    101
#define WALL_TW       208   /* thumbnail */
#define WALL_TH       156
#define WALL_RECENT_N 5     /* "yours" keeps the last stock pictures used */

/* Collections = the picker's tabs: WALL_TAB_YOURS, then eleven sets of stock pictures. */
#define WALL_TAB_YOURS 0
#define WALL_TAB_N      12
#define WALL_SET_MAX   12   /* also enough for yours: 5 used, my photo, plain */
#define WALL_DAILY_ALL 1    /* prefs wall_daily: 0 off, 1 from all, 1 + tab = from that collection */

/* ---- core/wall_list.c ---- */

int         wall_chosen(void);          /* the saved choice, WALL_NONE = never */
int         wall_current(void);         /* what is shown: the choice, or hills when it is missing or was never made */
int         wall_is_stock(int id);
const char *wall_name(int id);          /* shown: "Hills", ..., "My photo", "Plain"; good until the next call */
const char *wall_file(int id);          /* the shipped picture's file name without its ending: "hills" */
const char *wall_label(void);           /* for a settings row or tile: the name, or "new every day" */
int         wall_use(int id);           /* chosen by hand: saves it, stops the daily change. 0 = saved */
int         wall_use_today(int id);     /* a surprise: the daily change goes on tomorrow */
const char *wall_tab_name(int tab);
int         wall_first_look(int dots);     /* the first start chose a look: saves it, with its own wallpaper unless one was chosen; 0 = saved */
int         wall_tab_at(int pos);          /* the tab at a place on screen, and back */
int         wall_tab_pos(int tab);
int         wall_set_of(int id);        /* the tab that holds a stock picture; WALL_TAB_YOURS for the others */
int         wall_tab_items(int tab, int *ids);   /* ids[WALL_SET_MAX]; returns the count */
int         wall_can_remove(int id);    /* it can leave "yours": my photo, or a stock picture used before that is not in use now */
int         wall_remove(int id);        /* my photo: its cropped copy is deleted, hills when it was in use. 0 = done */
int         wall_surprise(int not_id);  /* a random stock picture: not not_id, not one of the last used */
int         wall_daily(void);
int         wall_daily_set(int mode);   /* 0 = saved */
const char *wall_daily_name(int mode, char *buf, size_t cap);
/* The daily change: call when something happens anyway (start, screen on, Home).
 * One comparison; on a new day it picks and saves the next picture and returns
 * 1. Nothing happens while the clock is not set. */
int         wall_day_check(void);

/* ---- core/wallpaper.c ---- */

int         wall_readable(int id);      /* its file is there */
int         wall_custom_exists(void);
int         wall_delete_custom(void);   /* 0 = gone; the photo it was made from stays */
unsigned    wall_gen(void);             /* bumps when the choice or the user's picture changes */
void        wall_changed(void);

/* SCREEN_W x SCREEN_H ARGB8888, malloc'd (caller frees); NULL when it cannot
 * be read. The user's picture comes back graded (wall_grade). */
uint32_t   *wall_pixels(int id);
/* Keeps the lock's light text readable on any picture: one gain so the 90th
 * percentile of the luma under the status line, clock and hint is <= 88, then
 * a soft dark ramp at the top and the foot. Stock art is drawn dark and is
 * never graded. */
void        wall_grade(uint32_t *px);
/* Bilinear view of src: (cx, cy) in source pixels lands on the screen centre,
 * scale = screen px per source px. dst: SCREEN_W x SCREEN_H. */
void        wall_crop(const uint32_t *src, int sw, int sh, double cx, double cy, double scale, uint32_t *dst);
int         wall_save_custom(const uint32_t *px);   /* ungraded crop; 0 = saved */

SDL_Texture *wall_texture(SDL_Renderer *r, int id);   /* full screen, opaque; NULL = unreadable */
SDL_Texture *wall_thumb(SDL_Renderer *r, int id);     /* WALL_TW x WALL_TH */

/* Editor hand-off (one slot). id: a wallpaper to look at full size, or WALL_CUSTOM
 * with the picture's path to crop. back: shell_back() once it was set (the
 * Photos picker returns to Settings). */
void wall_edit_request(int id, const char *path, int back);
int  wall_edit_take(int *id, char *path, size_t cap, int *back);
/* The full-size look tells the picker which picture was on screen when it closed. */
void wall_look_done(int id);
int  wall_look_take(void);   /* WALL_NONE = nothing new */
