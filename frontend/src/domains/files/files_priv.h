/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Files domain internals: files_screen.c (state, input routing), files_list.c
 * (lazy listing, selection), files_ops.c (ops sheet, open, unsupported file),
 * files_name.c (rename / new folder), files_xfer_ui.c (transfer panels; the
 * worker is files_xfer*.c), files_view.c + files_sheets.c (Modern UI drawing; files_view_c.c
 * Console UI lists). */
#include "core/screen.h"
#include "core/fsx.h"
#include "core/kb_form.h"
#include <sys/types.h>
#include <time.h>

#define MAX_ENTRIES 16384   /* listing cap; the array grows on demand (files_list.c) */
#define MAX_P 1024
#define MAX_VIS 9
#define FS_NAME 256
typedef enum { LVL_ROOTS = 0, LVL_BROWSE = 1, LVL_TRASH = 2 } files_lvl_t;   /* LVL_TRASH: files_trash_ui.c */
/* Roots tabs: the cards, saved SMB / FTP servers (files_rnet*.c), the web companion (files_net.c). */
typedef enum { TAB_LOCAL = 0, TAB_NET = 1, TAB_COMP = 2, TAB_COUNT = 3 } roots_tab_t;
typedef enum { SHEET_NONE = 0, SHEET_OPS, SHEET_INFO, SHEET_NAME, SHEET_XFER, SHEET_RESULT, SHEET_UNSUP, SHEET_NETFORM, SHEET_DEL, SHEET_TEXT } sheet_t;
typedef enum { CLIP_NONE = 0, CLIP_COPY = 1, CLIP_MOVE = 2 } clip_mode_t;
typedef enum { KIND_DIR = 0, KIND_AUDIO, KIND_VIDEO, KIND_BOOK, KIND_IMAGE, KIND_ROM, KIND_TEXT, KIND_OTHER } fkind_t;
/* statd 0: size / mtime / writable not read yet (name sort stats rows lazily). */
typedef struct { char name[FS_NAME]; int is_dir, writable, selected, statd; fkind_t kind; off_t size; time_t mtime; } f_entry_t;

extern files_lvl_t fs_lvl;
extern roots_tab_t fs_tab;
extern int fs_root_sel, fs_count, fs_sel, fs_ops_sel, fs_del_sel, fs_select_mode, fs_truncated;
extern sheet_t fs_sheet;
extern clip_mode_t fs_clip_mode;
extern char fs_drive_root[MAX_P], fs_drive_name[32], fs_cwd[MAX_P];
extern f_entry_t *fs_entries;
/* Clipboard (copy / move held for "paste here"): names inside fs_clip_dir.
 * fs_clip_remote: held on server fs_clip_srv (pasting on the card downloads). */
extern char fs_clip_dir[MAX_P];
extern char (*fs_clip_names)[FS_NAME];
extern int  fs_clip_n, fs_clip_remote;
extern char fs_clip_srv[16];
/* Browsing a saved server: fs_drive_root is "/", fs_cwd a path on it. */
extern int  fs_remote;
extern char fs_remote_id[16];

/* files_list.c: listing, paths, selection */
void fs_jpath(char *o, size_t c, const char *a, const char *b);
const char *fs_fext(const char *n);
const char *fs_ktag(const f_entry_t *e);
void fs_fsize(char *o, size_t c, off_t sz, int dir);
void fs_sd1_root(char *o, size_t c);
void fs_card_path(char *o, size_t c, const char *path);   /* "sd1/roms": never /mnt/SD1 in the UI */
/* SD2: $POCKET_SD2_ROOT (desktop: present when the folder exists) or /mnt/SD2
 * (present only while it is a mount point in /proc/mounts). Read on entering
 * Files and on coming back to the drives; no polling. */
const char *fs_sd2_root(void);
int  fs_sd2_present(void);
void fs_sd2_refresh(void);
void fs_load_dir(const char *path);        /* remote: starts a listing (files_rnet.c) */
fkind_t fs_classify(const char *name, int dir);
int  fs_reader_opens(const char *name);   /* EPUB / PDF / comic: the reader can open it */
/* Remote listings fill the rows here: reset (adds ".." below the root), push, finish (sort, focus `keep`). */
void fs_list_reset(const char *path);
f_entry_t *fs_push_entry(void);
void fs_list_finish(const char *keep);
int  fs_list_sort(void);                   /* prefs the listing was built with */
int  fs_list_hidden(void);
void fs_reload_select(const char *name);   /* reload fs_cwd, focus `name` if present */
void fs_go_up(void);
int  fs_at_top(void);                      /* at the drive's top: B goes to the drive list */
void fs_entry_ensure(int i);               /* stat a lazily listed row */
int  fs_is_playing(const f_entry_t *e);
int  fs_sel_count(void);
int  fs_sel_has_playing(void);
int  fs_has_parent(void);                  /* row 0 is ".." */
void fs_clear_sel(void);
void fs_select_all(int on);
int  fs_all_selected(void);
/* The marked names, or the focused one when nothing is marked. Returns count;
 * *out is malloc'd (caller frees). */
int  fs_targets(char (**out)[FS_NAME]);
/* Delete confirmation (SHEET_DEL, files_ops.c; drawn in files_sheets.c): named,
 * cancel focused (fs_del_sel 0 = cancel, 1 = delete); B / cancel return to the
 * sheet it was opened from. */
void fs_del_title(char *out, size_t n);
void fs_del_action(app_ctx_t *ctx, input_action_t act);
int  fs_del_trash(void);                   /* the dialog moves to the trash (1) or deletes for good (0) */

/* files_trash_ui.c: the trash place (R-04; storage in core/trash.h) */
void        fs_trash_refresh(void);        /* item counts per card: on entering / returning to the drive list */
int         fs_trash_rows(void);           /* trash rows under the cards (a card's trash with items) */
int         fs_trash_row_card(int i);
void        fs_trash_row_text(int i, char *out, size_t cap);   /* "sd1 · 3 items" */
void        fs_trash_enter(app_ctx_t *ctx, int card);
void        fs_trash_action(app_ctx_t *ctx, input_action_t act);
void        fs_trash_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *fs_trash_hint(void);
const char *fs_trash_meta(void);
int         fs_trash_sheet(void);          /* its own sheet open */
int         fs_trash_card_open(void);      /* the card whose trash is open */

/* files_ops.c: file ops sheet, opening files, unsupported-file sheet */
int  fs_ops_count(void);
int  fs_ops_id(int i);
enum { OP_PLAY = 0, OP_COPY, OP_MOVE, OP_RENAME, OP_NEWDIR, OP_SELALL, OP_INFO, OP_DELETE, OP_PASTE, OP_XFER, OP_WALL, OP_DROP };
const char *fs_ops_label(int id);
int  fs_ops_dim(int id);
void fs_ops_open(void);
void fs_ops_action(app_ctx_t *ctx, input_action_t act);
void fs_open_entry(app_ctx_t *ctx);
extern int fs_unsup_sel;
void fs_unsup_action(app_ctx_t *ctx, input_action_t act);
void fs_info_open(void);
void fs_info_close(void);

/* files_text.c / files_text_draw.c: read-only text viewer (SHEET_TEXT, files_text.h) */
void        fs_text_open(app_ctx_t *ctx, const char *path, const char *name);
void        fs_text_action(app_ctx_t *ctx, input_action_t act);
void        fs_text_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *fs_text_hint(void);
const char *fs_text_meta(void);
int         fs_text_modal(void);   /* the "not text" question */

/* files_name.c: rename / new folder with the on-screen keyboard */
int  fs_name_check(const char *name, char *why, size_t cap);   /* 0 = valid on exFAT */
void fs_name_open(app_ctx_t *ctx, int rename);
void fs_name_action(app_ctx_t *ctx, input_action_t act);
void fs_name_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *fs_name_hint(void);

/* files_xfer_ui.c: progress panel, conflict dialog, results */
int  fs_xfer_begin(app_ctx_t *ctx, int op, const char *src_dir, const char (*names)[FS_NAME], int n, const char *dst);
/* XF_GET / XF_PUT with saved server srv (policy: see xf_start_net). 0 = started. */
int  fs_xfer_begin_net(app_ctx_t *ctx, int op, const char *srv, const char *src_dir, const char (*names)[FS_NAME], int n,
                       const char *dst, int policy);
int  fs_xfer_modal(void);                  /* conflict dialog up (Files on screen) */
void fs_xfer_action(app_ctx_t *ctx, input_action_t act);
void fs_xfer_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *fs_xfer_hint(void);
const char *fs_xfer_meta(void);            /* "copying 42%" while hidden */
void fs_xfer_tick(app_ctx_t *ctx, int files_current);
int  fs_xfer_pct(void);                    /* -1 none */

void files_render(app_ctx_t *ctx, SDL_Renderer *r);
void fs_render_sheet(app_ctx_t *ctx, SDL_Renderer *r);   /* files_view.c: ops / info / unsupported */
/* Panel type and spacing (files_sheets.c): Modern UI keeps its Keybed numbers,
 * Console UI reads the interface metrics. c = console, pw = panel width,
 * t / p / s / mt = title / primary / secondary / meta px, kh = key height,
 * pad = inner margin, lh = info line pitch. */
typedef struct { int c, pw, t, p, s, mt, kh, pad, lh; } pm_t;
/* What the list shows, shared by both interfaces (files_view_data.c). */
typedef struct { const char *name, *role; int have, pct, low; char space[64]; double avail, total; } fs_card_t;   /* pct: used; low: < 10 % free */
const fs_card_t *fs_cards(int *n);                      /* sd1, sd2; n = rows to show */
void        fs_drive_label(char *out, size_t cap);      /* crumb chip */
const char *fs_crumb_path(void);                        /* open folder below the drive */
void        fs_count_label(char *out, size_t cap);      /* "12 items" */
int         fs_marking(void);                           /* rows show check boxes */
int         fs_banner(char *out, size_t cap, const char **right);   /* 1: "2 of 9 selected" / "holding copy ..." */
int         fs_first_row(int visible);                  /* edge scrolling, reset per folder */
void        fs_empty_render(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w);
/* Small sheet with a title, one line of text and two keys (delete, trash). */
void fs_ask_sheet(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *sub, const kb_btn_t keys[2], int sel);
pm_t fs_pm(void);
int  fs_page_rows(void);                                  /* rows per page (left / right paging) */
/* files_view_c.c: Console UI lists */
int  fs_kind_icon(fkind_t k);
void fs_tile(SDL_Renderer *r, const theme_t *th, int x, int cy, int icon, int foc, SDL_Color ink);
int  fs_c_page_rows(void);
void fs_c_render_roots(app_ctx_t *ctx, SDL_Renderer *r);
void fs_c_render_browse(app_ctx_t *ctx, SDL_Renderer *r);

/* Files -> Network tab: saved SMB / FTP servers and remote browsing
 * (files_rnet.c state + input, files_rnet_draw.c drawing, files_rnet_form.c
 * the add / edit form; the helper process is files_netfs.c). */
void        fs_rnet_enter(void);
int         fs_rnet_action(app_ctx_t *ctx, input_action_t act);   /* tab keys; 1 = consumed */
void        fs_rnet_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *fs_rnet_hint(void);
void        fs_rnet_list(const char *path, const char *keep);   /* async listing of a remote folder */
void        fs_rnet_tick(app_ctx_t *ctx);                       /* applies finished listings / streams */
int         fs_rnet_loading(void);
const char *fs_rnet_error(void);                                /* listing failed: why, else NULL */
int         fs_rnet_browse_action(app_ctx_t *ctx, input_action_t act);   /* empty / error rows; 1 = consumed */
void        fs_rnet_render_empty(app_ctx_t *ctx, SDL_Renderer *r, int y);
void        fs_rnet_open(app_ctx_t *ctx);                       /* A on a remote file */
void        fs_rnet_leave(void);                                /* back on the tab */
/* files_rpics.c: opening a picture (a remote-pictures session for Photos), song or book without the transfer panel. */
void        fs_rnet_open_file(app_ctx_t *ctx, const f_entry_t *e);
void        fs_rpics_tick(app_ctx_t *ctx);                      /* opens a song / book that arrived */
int         fs_rpics_opening(void);                             /* a song / book is still arriving */
void        fs_rpics_cancel_open(void);                         /* B: stop it, partial file removed */
void        fs_rpics_stop(void);                                /* cancels fetches, deletes the picture cache */
void        fs_rnet_connect(int i);                             /* open saved server i */
int         fs_rnet_at_shares(void);                            /* the share list of an smb server saved without a share */
/* files_rnet_disc.c: "find on this network" (the nearby list, inside the tab). */
int         fs_disc_on(void);
void        fs_disc_start(void);
void        fs_disc_close(void);                                /* stops a running search */
void        fs_disc_action(app_ctx_t *ctx, input_action_t act);
void        fs_disc_tick(app_ctx_t *ctx);                       /* reads new result lines */
void        fs_disc_render(app_ctx_t *ctx, SDL_Renderer *r);    /* files_rnet_draw.c */
const char *fs_disc_hint(void);
/* files_rnet_form.c: add / edit a server (SHEET_NETFORM). */
void        fs_form_open(const char *id);                       /* NULL = add */
void        fs_form_open_found(int smb, const char *name, const char *host);   /* add, filled in */
void        fs_form_action(app_ctx_t *ctx, input_action_t act);
void        fs_form_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *fs_form_hint(void);
void        fs_form_wifi(app_ctx_t *ctx);                       /* settings -> connections -> wi-fi */

/* Files -> Companion tab: LAN web companion card (files_net.c). */
void        fs_net_enter(void);
int         fs_net_action(app_ctx_t *ctx, input_action_t act); /* 1 = consumed */
void        fs_net_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *fs_net_hint(void);
