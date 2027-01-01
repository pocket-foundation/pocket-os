/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Settings panel geometry and type sizes for both interfaces
 * (docs/ux/console-ui.md). Modern ui keeps the Keybed numbers it always had;
 * console ui reads ui_m(), so text size grows type and rows with it. Every
 * value is a runtime call: never use these in static initialisers. */

#include "core/types.h"
#include "core/ui.h"
#include "core/kb_form.h"

/* Full-width panel (controls, system, setup): the content box minus 10 px. In the new look (ui_dots()) it is the whole page. */
#define PNL_X (ui_dots() ? 0 : 32)
#define PNL_Y (ui_dots() ? 0 : 86)
#define PNL_W (ui_dots() ? SCREEN_W : 960)
#define PNL_H (SCREEN_H - HINTBAR_H - PNL_Y - 10)       /* 610 modern, 600 console */
#define PNL_HEAD (ui_dots() ? 82 : ui_console() ? 96 : 84)              /* title band inside the panel */
#define PNL_LIST_Y (PNL_Y + PNL_HEAD)
#define PNL_ROW_H (ui_dots() ? ui_px(62) : ui_console() ? ui_m()->row_h_sm : 64)
#define PNL_PITCH (PNL_ROW_H + (ui_dots() ? 8 : ui_console() ? ui_m()->row_gap : 4))
#define PNL_ROWS (pn_rows())

/* Type roles inside panels and dialogs. */
#define pn_title_px ui_title_px
static inline int pn_sub_px(void)   { return ui_dots() ? ui_px(18) : ui_meta_px(); }
static inline int pn_big_px(void)   { return ui_console() ? ui_m()->heading_px : 26; }   /* dialog question */
static inline int pn_label_px(void) { return ui_dots() ? ui_px(23) : ui_console() ? ui_m()->primary_px : 22; }   /* 28 */
static inline int pn_value_px(void) { return ui_dots() ? ui_px(19) : ui_console() ? ui_m()->secondary_px : 20; } /* 24 */
static inline int pn_key_px(void)   { return ui_console() ? ui_m()->secondary_px : 20; } /* key legends */
static inline int pn_key_h(void)    { return ui_console() ? ui_px(68) : 56; }
static inline int pn_body_px(void)  { return ui_dots() ? ui_px(20) : ui_console() ? ui_px(22) : 18; }            /* help, body copy */
static inline int pn_line(int px)   { return px * 4 / 3 + 2; }                          /* wrapped line pitch */
/* Arrow / chevron half-height for a text size. */
static inline int pn_arrow(int px)  { return px >= 24 ? 9 : 6; }
/* List rows that fit in the full panel above a two-line footer. */
static inline int pn_rows(void) {
    if (!ui_console()) return 7;
    return ui_rows_fit(PNL_H - PNL_HEAD - 2 * pn_line(pn_body_px()) - 16, PNL_ROW_H, PNL_PITCH - PNL_ROW_H);
}
