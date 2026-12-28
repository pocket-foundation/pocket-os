/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include "core/kb.h"

/* Local Keybed helpers for the in-game menus (flat rows, steppers). */

/* Menu row: focused = kb_focus_row, else a flat `surface` fill (radius 14). */
void gui_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int focused);
/* Value stepper: track well with left/right chevrons and a 16 px value. */
void gui_stepper(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h,
                 const char *val, int focused);
/* Prev / play-pause / next transport right-aligned at rx on a row of height h. */
void gui_transport(SDL_Renderer *r, const theme_t *th, int rx, int y, int h, int playing, int focused);
/* Dark system tag chip (mono-ish 16 px) at (x, y); returns its width. */
int  gui_tag(SDL_Renderer *r, font_ctx_t *f, int x, int y, const char *tag);
/* Panel header: green back chevron (sub-views), title, optional muted badge. */
void gui_header(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
                int back, const char *title, const char *badge, SDL_Color badge_col);

/* Text over at most max_lines lines, the last one with an ellipsis when it goes
 * on. Returns the lines used; r NULL = only count. y = top of the first line. */
int  gui_wrap(SDL_Renderer *r, font_ctx_t *f, const char *text, int x, int y, int w, int px, int line_h, int max_lines,
              int style, SDL_Color c);

/* The tabs of an app inside Games, under the top bar (both looks); L1 / R1 switch them. */
void gui_tabs(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const char *const *lb, int n, int tab);
/* 1 = the text fits beside the tabs drawn last, at the right edge (big letters: often not). */
int  gui_tabs_room(font_ctx_t *f, const char *text, int px);

/* ---- console ui (docs/ux/console-ui.md) ---- */
#include "core/motion.h"
/* Bottom sheet (mock .sheet): veil over the content, a bg panel 56 px in from
 * each side standing on the hint bar, 30 px top corners and the 2 px control
 * edge, rising MO_SHEET from 40 px lower (start: gui_sheet_open(mo)). Title
 * (title_px) with an optional muted sub on its line. h = panel height (capped
 * to the content area). Returns the y of the first row; *x / *w = row box. */
void gui_sheet_open(motion_t *mo);
int  gui_sheet(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int h, const char *title,
               const char *sub, motion_t *mo, int *x, int *w);
/* Sheet height for n rows of the compact console row (+ extra px). */
int  gui_sheet_h(int n, int extra);
/* Console list row: kb_row background, primary label, optional right value
 * (secondary, muted, at most 46 % of the row). */
void gui_big_row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h,
                 const char *label, const char *value, int focused);
/* Held D-pad (docs/ux/console-ui.md, "Held keys"): a focus move that lands while
 * the plate or the list scroll is still gliding, or a wrap (a jump of at least
 * wrap_span items; 0 = none), makes the plate jump instead of chaining springs;
 * single taps keep the spring. Call once per frame with the focused index
 * before drawing the plate. 1 = it jumped: snap the scroll too (motion_set). */
int  gui_slide_hold(kb_slide_t *s, const motion_t *scroll, int *last, int sel, int wrap_span);
