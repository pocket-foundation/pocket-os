/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Interface choice: two looks over the same screens and the same menus.
 *
 *   console ui (UI_CONSOLE, default) — v5 "fun edition", docs/pocketos-v5-fun-mock.html
 *       over the v4 "Roomy" base (docs/pocketos-v4-large-mock.html), extras in core/fun.h:
 *       big type (28 px primary), 100 px rows, 4–5 choices per screen,
 *       inverse-fill focus on rows and keys, 76 / 72 px bands.
 *       Text size steps (standard / large / extra large) scale type and rows.
 *   modern ui (UI_MODERN) — "Keybed", docs/pocketos-v3-te-mock.html:
 *       20 px primary, 64 px rows, inverse-fill focus, 70 / 62 px bands.
 *
 * Both looks show every menu: nothing is hidden in console ui. Screens read
 * their sizes from ui_m() instead of hard-coding them, so one layout routine
 * serves both. Chosen on first boot (default console), changed in settings ›
 * look › interface. prefs: ui_mode, ui_text. POCKETOS_UI_MODE=modern|console
 * overrides it for snapshots. */
#include "core/types.h"

typedef enum { UI_CONSOLE = 0, UI_MODERN = 1 } ui_mode_t;

typedef struct {
    int console;      /* 1 = console ui */
    /* bands */
    int topbar_h, hintbar_h;
    int band_title_px, band_crumb_px, band_status_px;
    /* type roles */
    int display_px;   /* big numbers, lock clock label */
    int title_px;     /* screen / sheet titles */
    int heading_px;   /* section headings, card titles */
    int primary_px;   /* row titles, key labels */
    int secondary_px; /* sub-labels, help lines */
    int meta_px;      /* the floor: counters, chips, hint meta */
    /* lists */
    int row_h;        /* standard row */
    int row_h_sm;     /* compact row (sheets, dense lists) */
    int row_gap;
    int row_r;        /* row radius */
    int row_pad;      /* left / right text inset in a row */
    int icon_tile;    /* row icon tile edge */
    int icon_px;      /* glyph size inside a tile */
    int margin;       /* screen side margin */
    /* keys and controls */
    int key_h, key_r, key_px;
    int toggle_w, toggle_h;
    int tabs_h, tab_px;
    int section_px;   /* section label text */
    int keycap_h, keycap_px, hint_px, hint_meta_px;
    int sheet_row_h;
    int panel_r;      /* sheet / dialog radius */
} ui_metrics_t;

ui_mode_t           ui_mode(void);
static inline int   ui_console(void) { return ui_mode() == UI_CONSOLE; }
/* 1 = the new look: flat tiles on black, dot letters where the handheld speaks (core/dots.h, docs/console-ui-mock.html).
 * Settings > look > interface; the same screens and menus as Console UI, so ui_console() stays 1. Tests: POCKETOS_UI_LOOK=dots. */
int                 ui_dots(void);
/* 1 = its light colours (settings > look > mode); dark is the default, also after an update. Tests: POCKETOS_UI_LIGHT=1. */
int                 ui_light(void);
/* 1 = the bottom button (B) confirms and A goes back, in PocketOS's own screens only (settings >
 * buttons > confirm with). Code keeps saying A for confirm and B for back: main_input.c swaps the
 * press, kb_keychip() the letter, ui_ab() the A and B standing alone in a sentence (four calls stay valid). */
int                 ui_swap_ab(void);
const char         *ui_ab(const char *text);
const ui_metrics_t *ui_m(void);
/* Rows of height row_h + row_gap that fit in h px (at least 1). */
int                 ui_rows_fit(int h, int row_h, int gap);
/* Edge scrolling for every list and grid (rows for grids): *first moves only
 * when sel would leave the visible window [first, first + visible), and by the
 * least amount; then it is clamped to [0, max(0, count - visible)]. Keep *first
 * in persistent state and reset it to 0 when the list's content changes. */
void                ui_scroll_follow(int *first, int sel, int visible, int count);
/* The cursor of every list of rows: Up / Down a row, Left / Right and L2 / R2 a page (held: they
 * repeat), stopping at both ends. 1 = it was one of these keys. A list whose Left / Right do
 * something else (tabs, a value) handles those before it calls this. */
int                 ui_list_nav(input_action_t act, int *sel, int count, int page);
/* Scale a console px value by the text-size step (1.00 / 1.15 / 1.30);
 * modern ui returns px unchanged. */
int                 ui_px(int px);
/* Content box between the bands. */
static inline int   ui_content_top(void) { return ui_m()->topbar_h; }
static inline int   ui_content_bot(void) { return 768 - ui_m()->hintbar_h; }
