/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Photos domain internals.
 *   photos_screen.c  state, folder listing, grid + sheet actions, vtable
 *   photos_grid.c    the wall: picture cells, album tiles, the line about the focused item
 *   photos_sheet.c   the two Y sheets (wall: sort + slideshow; viewer: slideshow + this photo)
 *   photos_trash.c   deleted photos: move to the trash, the trash wall and its sheet
 *   photos_viewer.c  viewer state + actions, slideshow, view composition
 *   photos_vdraw.c   viewer rendering (picture, info overlay, hints)
 *   photos_pump.c    main-thread side of the decoder: job choice, thumb LRU
 *   photos_worker.c  the one decoder thread (SDL_Thread + completion event)
 *   photos_decode.c  stb_image (private static copy), downscale, rotate, EXIF
 *   photos_cache.c   on-disk thumbnail cache
 * Pictures on a network place (Files -> network) come through
 * core/remote_pics.h: the viewer opens at once on the server folder's list and
 * photos_pump.c decodes a picture once its fetched copy is on the card.
 * Memory bounds: one decode in flight (worker), <= PH_LRU thumb textures,
 * two decoded viewer pictures (current + one preload) of <= PH_VIEW_MAX_PX. */
#include "core/screen.h"
#include "core/ui.h"
#include <stdint.h>
#include <sys/types.h>
#include <time.h>

#define PH_MAX_ENTRIES 512
#define PH_MAX_P       1024
/* The wall: 4:3 cells, the picture fills the cell and is drawn 1:1 (a thumb
 * is made at the cell size, so nothing is scaled per frame). Console UI 3
 * across (308 x 231, two rows and a peek), Modern UI 5 across (180 x 135, four rows). */
typedef struct { int x, y, cw, ch, gx, gy, cols, rows, rad; } ph_geo_t;
static inline ph_geo_t ph_geo(void) {
    if (ui_dots()) return (ph_geo_t){6, 78, 318, 238, 6, 6, 3, 2, 16};   /* photos_dots.c */
    if (ui_console()) return (ph_geo_t){32, TOPBAR_H + 58, 308, 231, 18, 18, 3, 2, 18};
    return (ph_geo_t){32, TOPBAR_H + 50, 180, 135, 15, 12, 5, 4, 12};
}
static inline int ph_cols(void) { return ph_geo().cols; }
static inline int ph_rows(void) { return ph_geo().rows; }
#define PH_LRU         30    /* thumb textures kept: Modern 30 x 97 KB, Console the first 18 x 285 KB (~5 MB) */
static inline int ph_lru(void) { return ui_console() ? 18 : PH_LRU; }
#define PH_ALBUM_SCAN  4096  /* entries of a folder read for its tile (cover + count); past that no count */
#define PH_VIEW_MAX_W  2048  /* viewer decode bound: 2x the 1024x768 screen */
#define PH_VIEW_MAX_H  2048
#define PH_VIEW_MAX_PX (2048L * 1536L)
#define PH_JPEG_MAX_PX (24L * 1000 * 1000)   /* refused before decoding */
#define PH_OTHER_MAX_PX (12L * 1000 * 1000)  /* PNG / BMP / GIF keep whole files in RAM */
#define PH_DEPTH       8
#define PH_ERR_FETCH   3

typedef struct {
    char   name[256];
    int    is_dir;
    int    special;   /* the RetroArch screenshots folder shown at the root */
    int    bad;       /* thumbnail could not be made (a folder: it has no picture to show) */
    int    probed;    /* a folder: its tile was looked up (n_photos, n_dirs) */
    int    n_photos;  /* a folder: pictures in it, -1 = more than PH_ALBUM_SCAN entries */
    int    n_dirs;    /* a folder: folders in it */
    off_t  size;
    time_t mtime;
    int    tr, tr_card;   /* in the trash: which item, of which card (photos_trash.c) */
} ph_entry_t;

/* ---- browse state (photos_screen.c) ---- */
extern ph_entry_t ph_entries[PH_MAX_ENTRIES];
extern int  ph_count, ph_sel, ph_top_row, ph_sort_date, ph_slide_s;
extern int  ph_sheet, ph_sheet_sel;    /* options sheet open + focused key */
extern char ph_cwd[PH_MAX_P];
extern unsigned ph_gen;                /* bumps on every listing change */
extern int  ph_remote;                 /* the entries are a network folder (core/remote_pics.h) */
extern int  ph_truncated;              /* the folder has more than PH_MAX_ENTRIES entries */
extern int  ph_pick;                   /* opened by Settings to choose a lock wallpaper: A hands the picture to the editor */

int  ph_entry_path(int idx, char *out, size_t cap);
int  ph_photo_count(void);             /* non-folder entries */
int  ph_next_photo(int idx, int dir);  /* next photo index from idx in dir, -1 none */
void ph_root_dir(char *out, size_t cap);
int  ph_at_root(void);
void ph_reload(void);                 /* lists the open folder again; the cursor stays where it is */
const char *ph_folder_label(void);     /* "photos" / "screenshots" / leaf name */

/* ---- viewer (photos_viewer.c) ---- */
typedef struct {
    uint32_t *px;          /* ARGB8888, alpha already flattened onto the canvas */
    int       w, h;        /* decoded size, EXIF orientation applied */
    int       ow, oh;      /* original pixel size (upright) */
    int       idx;         /* entry index, -1 = empty slot */
    unsigned  gen;         /* ph_gen it belongs to */
    int       err;         /* 0 ok, 1 too large, 2 unreadable, PH_ERR_FETCH not fetched from the server */
    char      taken[24];   /* EXIF DateTimeOriginal "YYYY:MM:DD HH:MM:SS" or "" */
} ph_pic_t;

extern int      phv_open;      /* viewer level active */
extern int      phv_idx;       /* entry shown */
extern int      phv_info;      /* info overlay */
extern int      phv_zoom;      /* index into zoom steps, 0 = fit */
extern int      phv_rot;       /* user quarter turns, clockwise */
extern int      phv_slide;     /* slideshow running */
extern int      phv_dir;       /* last step direction: the preload follows it */
extern int      phv_direct;    /* opened from Files: Back returns there */
extern int      ph_from_files; /* this visit came from the file explorer: no recent activity */
extern ph_pic_t phv_cur, phv_next;
extern Uint32   phv_hint_until;
extern Uint32   phv_pos_until;   /* "n / m" chip until (open, step) */
extern int      phv_sheet, phv_sheet_sel;   /* Y: viewer options (info, lock wallpaper) */

void phv_enter(app_ctx_t *ctx, int idx, int slideshow);
void phv_leave(app_ctx_t *ctx);
void phv_action(app_ctx_t *ctx, input_action_t act);
void phv_tick(app_ctx_t *ctx);                 /* slideshow clock, once per render */
void phv_pic_free(ph_pic_t *p);
void phv_mark_dirty(void);
int  phv_zoom_pct(void);                        /* percent of original pixels */
SDL_Texture *phv_view_texture(SDL_Renderer *r); /* composed 1024x768 view, NULL while loading */
void phv_shutdown(void);
void phv_render(app_ctx_t *ctx, SDL_Renderer *r);  /* photos_vdraw.c */
void phv_slide_start(app_ctx_t *ctx);           /* from the photo on screen (viewer options) */
void phv_gone(app_ctx_t *ctx);                  /* the photo on screen was moved away: the next one, or back */
int  phv_wall_ok(void);                         /* a picture on the card: it can be the lock wallpaper */

/* ---- main-thread decoder side (photos_pump.c) ---- */
void         ph_pump(SDL_Renderer *r);     /* collect results, submit next job */
SDL_Texture *ph_thumb_get(int idx);        /* NULL = not ready */
void         ph_thumb_draw(SDL_Renderer *r, SDL_Texture *t, int x, int y, int h);   /* its top h px, 1:1 */
int          ph_busy(void);                /* a decode is running or wanted */
void         ph_pump_shutdown(void);

/* ---- grid rendering (photos_grid.c) ---- */
void ph_grid_render(app_ctx_t *ctx, SDL_Renderer *r);

/* ---- the trash (photos_trash.c, storage core/trash.h) ---- */
extern int ph_trash;                   /* the wall shows the trash */
extern int pht_n;                      /* photos in it (both cards), read when Photos opens and after a change */
extern int pht_ask;                    /* its question is open: 1 this photo, 2 all */
void pht_count(void);
void pht_list(void);                   /* fills ph_entries, newest first */
void pht_close(void);
int  pht_path(int idx, char *out, size_t cap);
int  pht_days(int idx);                /* days it stays, -1 unknown */
int  pht_can_delete(int idx);
int  pht_delete(app_ctx_t *ctx, int idx);     /* 0 = moved, the list was read again */
int  pht_put_back(app_ctx_t *ctx, int idx);
int  pht_sheet_action(app_ctx_t *ctx, input_action_t act, int idx, int nk, int *open, int *sel);
void pht_sheet(app_ctx_t *ctx, SDL_Renderer *r, int idx, int nk, int sel, int foot);

/* ---- the Y sheets (photos_sheet.c): keys in named pairs ---- */
typedef struct { const char *label; int style; int dim; } ph_key_t;   /* style: KEY_* (core/kb.h) */
int  ph_sheet_move(int sel, input_action_t act, int nk);   /* D-pad over nk keys, two in a row */
void ph_sheet_draw(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *sub, const char *const sec[3],
                   const ph_key_t *k, int nk, int sel, const char *note, int foot);
int  ph_wall_keys(void);                        /* keys of the wall's sheet: 2 while choosing a wallpaper, else 6 */
void ph_slide_next_interval(void);              /* 3 -> 5 -> 10 -> 30 s */
void ph_wall_sheet(app_ctx_t *ctx, SDL_Renderer *r);     /* sort, slideshow */
void ph_viewer_sheet(app_ctx_t *ctx, SDL_Renderer *r);   /* slideshow, this photo */
