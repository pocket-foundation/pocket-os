/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Recent activity view of the Home domain: home_recent.c (rows, input,
 * actions), home_recent_draw.c (Keybed rendering). */
#include "domains/home/home_priv.h"
#include "core/kb.h"
#include "core/ui.h"

enum { HR_F_ALL = 0, HR_F_GAMES, HR_F_MUSIC, HR_F_VIDEOS, HR_F_BOOKS, HR_F_PHOTOS, HR_FILTERS };
enum { HR_ROW_HEAD = 0, HR_ROW_ITEM, HR_ROW_SESSION };
enum { HR_RESUME = 1, HR_GONE = 2 };   /* home_item_flags() bits */

#define HR_MAX_ROWS    (RECENTS_MAX + 8)
#define HR_CONT_MAX    3
/* Runtime: console ui uses its own rows (core/ui.h). */
#define HR_LIST_Y      (ui_console() ? KB_TABS_Y + ui_m()->tabs_h + 14 : 146)
#define HR_LIST_BOTTOM (ui_console() ? ui_content_bot() - 6 : 698)
#define HR_HEAD_H      (ui_console() ? ui_m()->section_px + 26 : 40)
#define HR_ITEM_H      (ui_console() ? ui_m()->row_h : 72)
#define HR_GAP         (ui_console() ? ui_m()->row_gap : 8)

typedef struct { int type, idx, cont; } hr_row_t;   /* idx into recents_list(); cont = in "continue" */

extern int hr_active, hr_filter, hr_sel, hr_scroll, hr_sheet, hr_sheet_sel, hr_confirm;
extern int hr_items;   /* history entries in the current filter (set by hr_rows) */

void home_recent_dots(app_ctx_t *ctx, SDL_Renderer *r, const hr_row_t *rows, int n);   /* home_recent_dots.c: the new look */
const char *hr_verb(const recent_item_t *it, int flags, int session);
const recent_item_t *hr_row_item(const hr_row_t *row);
int  hr_dots_row_y(const hr_row_t *rows, int idx);
const char *hr_dots_hint(const char *h);
const char *hr_dots_meta(void);
int  hr_rows(hr_row_t out[HR_MAX_ROWS]);
void hr_clamp(const hr_row_t *rows, int n);
int  hr_row_y(const hr_row_t *rows, int n, int idx);   /* top of row idx with the current scroll */
int  hr_sheet_count(const recent_item_t *it);
const recent_item_t *hr_session_item(void);             /* the music queue, NULL when idle */
