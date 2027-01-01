/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Cheats screen internals (games_cheats.c input, games_cheats_draw.c list,
 * games_cheats_pop.c sheet / warning / picker, cheat_form.c own-code form). */
#include <SDL.h>
#include "core/kb.h"
#include "core/screen.h"
#include "core/ui.h"
#include "domains/games/cheat_store.h"

enum { CM_LIST = 0, CM_SEARCH, CM_SHEET, CM_WARN, CM_PICKER, CM_PICK_OSK, CM_FORM };
enum { CT_ALL = 0, CT_ON, CT_MINE };
enum { CK_ADD = -1, CK_PICK = -2 };   /* list items that are not entries (mine tab, empty state keys) */
/* options sheet rows */
enum { SR_ALL_OFF = 0, SR_ADD, SR_EDIT, SR_DELETE, SR_START, SR_FILE, SR_CODES, SR_WARN, SR_COUNT };
#define GC_PICK_MAX 48

typedef struct {
    int  mode, tab, sel, filter_on;
    char filter[96];
    int  fld;                        /* focus on the filter box above the list */
    int  vis[CS_MAX + 2], nvis;      /* entry index, or CK_* */
    int  rebuild;
    /* options sheet */
    int  sh_rows[SR_COUNT], sh_n, sh_sel, sh_arm;
    int  undo[CS_MAX], nundo;        /* "turn back on (N)" for this visit */
    /* first-enable warning */
    int  warn_sel, warn_entry;
    /* match picker */
    int  pk_sel, pk_n, pk_search, pk_from_sheet;
    const char *pk_region;   /* the version of the game when every file is for another one */
    cdb_row_t pk_rows[GC_PICK_MAX];
    char pk_query[96];
    /* session */
    int  warned, before_done;
    char title[128], core[40];
    kb_slide_t slide;
    motion_t   scroll;
} gc_t;

extern gc_t g_gc;

/* Sizes per look (docs/ux/cheats.md §9). */
typedef struct {
    int x, w, list_y, list_bot, row_h, gap, sec_h, pad;
    int title_px, sub_px, chip_h, chip_px, word_px, help_y, help_px;
} gc_lay_t;
gc_lay_t gc_lay(void);

/* games_cheats.c */
void gc_rebuild(void);
int  gc_entry_at(int vis_i);           /* entry index of a list item, or CK_* */
void gc_toggle(app_ctx_t *ctx, int entry, int on);
void gc_turn_on(int entry);   /* writes "before cheats" first when it is the first cheat */
void gc_focus_entry(int entry);
/* games_cheats_draw.c */
void gc_band(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *crumb, const char *meta, int accent);
void gc_hintbar(app_ctx_t *ctx, SDL_Renderer *r, const char *hint, const char *meta);
void gc_draw_list(app_ctx_t *ctx, SDL_Renderer *r);
/* games_cheats_pop.c */
void gc_sheet_open(void);
void gc_sheet_action(app_ctx_t *ctx, input_action_t act);
void gc_sheet_draw(app_ctx_t *ctx, SDL_Renderer *r);
const char *gc_sheet_hint(void);
void gc_warn_open(int entry);
void gc_warn_action(app_ctx_t *ctx, input_action_t act);
void gc_warn_draw(app_ctx_t *ctx, SDL_Renderer *r);
void gc_picker_open(int from_sheet);
int  gc_picker_action(app_ctx_t *ctx, input_action_t act);   /* 2 = MENU */
void gc_picker_draw(app_ctx_t *ctx, SDL_Renderer *r);
const char *gc_picker_hint(void);
/* cheat_form.c */
void gc_form_open(int entry);          /* -1 = add a code */
int  gc_form_action(app_ctx_t *ctx, input_action_t act);     /* 1 = closed, 2 = MENU */
void gc_form_draw(app_ctx_t *ctx, SDL_Renderer *r);
const char *gc_form_hint(void);
void gc_sheet_text(int row, char *t, size_t tc, char *sub, size_t sc, char *val, size_t vc);

/* games_cheats_dots.c: the new look */
int  gc_dots_page(void);   /* rows of a page (L2 / R2) */
void gc_dots_list(app_ctx_t *ctx, SDL_Renderer *r);
void gc_dots_sheet(app_ctx_t *ctx, SDL_Renderer *r);
void gc_dots_warn(app_ctx_t *ctx, SDL_Renderer *r);
void gc_dots_picker(app_ctx_t *ctx, SDL_Renderer *r, int search, const char *say);
