/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The parts sheets and dialogs are made of, for both interfaces. Start here
 * for a new sheet: kb_panel() + ui_title_px() + kb_list_row() / kb_button*(),
 * or kb_confirm() for a question. Nothing here keeps state. */
#include "core/kb.h"
#include "core/ui.h"

/* Type sizes in sheets: console ui follows the text size setting. */
static inline int ui_title_px(void) { return ui_console() ? ui_m()->heading_px : 24; }     /* sheet title */
static inline int ui_label_px(void) { return ui_console() ? ui_m()->primary_px : 20; }     /* row label */
static inline int ui_value_px(void) { return ui_console() ? ui_m()->secondary_px : 18; }   /* row value, body copy */
static inline int ui_meta_px(void)  { return ui_console() ? ui_m()->meta_px : 16; }        /* counters, help: the floor */

/* Left edge / top edge of a centred sheet; y between the bands. */
static inline int ui_centre_x(int w) { return (SCREEN_W - w) / 2; }
static inline int ui_centre_y(int h) { return TOPBAR_H + (KB_CONTENT_H - TOPBAR_H - h) / 2; }

/* Row background in a sheet: console ui gives every row a plate, modern ui only the focused one. */
void kb_list_row(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int focused);

typedef struct { const char *label; kb_key_style_t style; int icon; } kb_btn_t;   /* icon: ICON_* + 1, 0 none */
#define KB_BTN_ICON(i) ((i) + 1)

/* A key with a centred label (px tall) and an optional icon before it. */
void kb_button(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h, int px,
               const kb_btn_t *b, int focused);
/* n keys from x: each as wide as its label (at least 160), `gap` apart. */
void kb_buttons(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int h, int px, int gap,
                const kb_btn_t *b, int n, int sel);
/* n equal keys that share the width w, 16 px apart. */
void kb_buttons_fill(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h, int px,
                     const kb_btn_t *b, int n, int sel);

/* The question before something is lost: title, wrapped body, cancel (green)
 * then the red action. sel 0 = cancel, which every caller focuses first. */
void kb_confirm(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, SDL_Rect box, const char *title, const char *body,
                const char *action, int sel);
/* Text over at most max_lines lines, the last one with an ellipsis when it goes
 * on. Returns the lines used; r NULL = only count. y = top of the first line. */
int kb_wrap(SDL_Renderer *r, font_ctx_t *f, const char *text, int x, int y, int w, int px, int line_h, int max_lines,
            int style, SDL_Color c);
