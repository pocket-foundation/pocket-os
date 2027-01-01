/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Files in the new look (ui_dots()): the same state, keys and words as files_view*.c, drawn with core/dkit.h.
 * files_dots.c pages and lists, files_dots_sheets.c menu, details and questions, files_dots_xfer.c copying,
 * files_dots_trash.c the trash, files_dots_net.c servers, files_dots_web.c the companion. */
#include "domains/files/files_priv.h"
#include "domains/files/files_xfer.h"
#include "core/dkit.h"
#include "core/trash.h"

#define FD_X      12    /* the list */
#define FD_W     622
#define FD_FULL  (SDL_Rect){6, 6, 1012, 692}
#define FD_TOP2  (SDL_Rect){646, 83, 372, 346}   /* right of a list under a page name: picture above, words below */
#define FD_LOW2  (SDL_Rect){646, 441, 372, 257}
#define FD_ROW   ui_px(62)
#define FD_ROW2  ui_px(78)   /* with a second line */

/* files_dots.c */
void fs_dots_render(app_ctx_t *ctx, SDL_Renderer *r);
int  fs_dots_page_rows(void);
const char *fs_dots_hint(const char *h);                 /* the hint of today in this look's words */
const char *fs_dots_kind(fkind_t k);                     /* "Folder", "Song" */
const char *fs_dots_pic(fkind_t k);
void fs_dots_folder(const dk_t *k, int x, int y);        /* 276 x 160 */
void fs_dots_big(const dk_t *k, fkind_t kind, int cx, int cy);
void fs_dots_switch(const dk_t *k, int rx, int cy, int on, int foc);   /* three dots, lit or out */

/* files_dots_sheets.c */
void fs_dots_sheet(app_ctx_t *ctx, const dk_t *k);
void fs_dots_details(const dk_t *k);
void fs_dots_text(app_ctx_t *ctx, SDL_Renderer *r);
/* Two or three keys in a panel; danger: the last one is red. Returns the y under the keys (extra: room kept there). */
int  fs_dots_choice(const dk_t *k, const char *title, const char *body, const char *const *keys, int n, int sel, int danger, int extra);

void fs_dots_xfer(const dk_t *k);                        /* files_dots_xfer.c */
void fs_dots_trash(app_ctx_t *ctx, const dk_t *k);       /* files_dots_trash.c */
void fs_dots_net(const dk_t *k);                         /* files_dots_net.c: servers, nearby */
void fs_dots_net_empty(const dk_t *k);
void fs_dots_form(app_ctx_t *ctx, const dk_t *k);
void fs_dots_web(const dk_t *k);                         /* files_dots_web.c */
int  fs_dots_net_none(void);                             /* no server saved: A finds, X adds */

/* What the old files keep to themselves. */
int  fs_xfer_foc(int *apply_all);                        /* files_xfer_ui.c: the chosen answer to a name that is taken */
const char *fs_xfer_verb(xf_op_t op, int past);
int  fs_net_sel(void);                                   /* files_net.c: 0 switch, 1 new pin / retry, 2 sign out all, 3.. browsers */
int  fs_trash_ksel(void);                                /* files_trash_ui.c */
int  fs_trash_asks(void);                                /* the last question before it is gone */
int  fs_trash_n(void);
int  fs_trash_sel(void);
const trash_item_t *fs_trash_item(int d);
void fs_trash_when(time_t t, char *out, size_t cap);     /* "Deleted yesterday" */
void fs_trash_words(char *t, size_t tn, char *sub, size_t sn, int *all);   /* title and text of its sheet */
typedef struct { const char *label; char v[200]; int foc, need, quiet; } fs_form_row_t;
typedef struct { fs_form_row_t row[6]; int n, key, nkeys, arm, edit; } fs_form_view_t;   /* key: 0 save, 1 test, 2 forget, -1 none */
int  fs_form_view(fs_form_view_t *v);                    /* files_rnet_form.c; 1 = its keyboard is up */
