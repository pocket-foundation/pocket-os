/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Media library internals shared by media_browse.c (data + input),
 * media_browse_files.c (the Folders tab), media_browse_draw.c (render, hints,
 * breadcrumb), media_browse_rows.c (rows), media_wall.c (albums wall),
 * media_page.c (details panel) and media_vthumb.c (video pictures). */

#include "domains/media/media_session.h"
#include "core/screen.h"
#include "core/theme.h"
#include "core/font.h"
#include "domains/media/media_browse.h"
#include <SDL.h>

#define BR_ROWS    8
#define MAX_ITEMS  512    /* folder entries / videos per list */
#define MAX_GROUPS 1024   /* albums / artists / playlists */

enum { MTAB_SONGS = 0, MTAB_ALBUMS, MTAB_ARTISTS, MTAB_PLAYLISTS, MTAB_FOLDERS, MTAB_COUNT };
enum { VTAB_ALL = 0, VTAB_FOLDERS, VTAB_UNFINISHED, VTAB_COUNT };
enum { FE_UP = 0, FE_DIR, FE_FILE };
enum { BV_GROUPS = 0, BV_TRACKS, BV_VIDEOS, BV_FILES };
/* Playlists tab rows: "new playlist…", "liked songs", then the playlists by name. */
enum { PLG_NEW = 0, PLG_LIKED, PLG_FIRST };

typedef struct {
    char name[128];   /* display: album / artist / playlist ("unknown album" when untagged) */
    char sub[128];    /* albums: album artist (else artist) */
    int  count;
    int  first;       /* library index of the group's first track (cover art), -1 = none */
} browse_group_t;
typedef struct { char name[256]; int kind; } fentry_t;

typedef struct {
    int            is_music, tab, kind, cnt;
    int           *sel, *scroll;
    const char    *drill_name;  /* non-NULL when a music group is open */
    int            liked_list;  /* the open group is "liked songs" */
    int            pl;          /* the open user playlist (media_playlist_*), -1 = none */
    int            move_from;   /* move mode in that playlist: the row picked up, -1 = off */
    int            move_at;     /* ... and where it would be put down */
    char           root[512];
    const char    *cwd;         /* explorer only */
    fentry_t       entries[MAX_ITEMS];
    browse_group_t groups[MAX_GROUPS];
    int            map[POCKET_MUSIC_MAX_TRACKS];   /* library / video indices of the rows (-1 = unavailable playlist item) */
} browse_view_t;

/* Builds the visible list for the current tab (clamps the cursor). */
void media_browse_build(browse_view_t *v);
/* The cached view (media_browse_draw.c), rebuilt first if invalidated. */
browse_view_t *media_browse_view(void);
/* media_browse_music.c: tag-based music lists. */
int  mb_groups(browse_view_t *v, int tab);   /* albums / artists / playlists into v->groups */
/* Songs (A-Z), or one group's tracks into map: playlist row `grp` (PLG_*), or
 * the album / artist whose raw keys are k1, k2 (from mb_group_keys) in disc /
 * track order. A user playlist keeps unavailable items (-1) and applies the
 * move-mode order of v (nullable). */
int  mb_tracks(const browse_view_t *v, int *map, int tab, int grp, const char *k1, const char *k2);
int  mb_row_pos(const browse_view_t *v, int row);   /* playlist position of a row (move mode) */
/* "i:<i,i,...>" of the available indices (malloc'd; NULL when none). */
char *mb_src_of(const int *idx, int n);
void mb_group_keys(int tab, const browse_group_t *g, char *k1, char *k2, size_t cap);
const char *mb_artist_of(const music_track_t *t);   /* album artist, else artist ("" = unknown) */

/* media_browse_rows.c: layout, rows, rail and mini display per interface. */
typedef struct { int x, y, h, bot, row_h, gap, rows, mini_y, mini_h; } mb_layout_t;   /* bot: where the list area ends */
void mb_layout(mb_layout_t *L);
/* How the current view is laid out: full-width rows, the albums wall, or a
 * details panel with the rows beside it (an open group, the video lists). */
enum { ML_LIST = 0, ML_WALL, ML_PAGE };
int  mb_mode(const browse_view_t *v);
void mb_page_geo(int *px, int *pw, int *lx, int *lw);   /* panel x / width, rows x / width */
/* The surface colour as an opaque fill (console ui's glass over the canvas colour):
 * a picture's rounded-corner mask painted in it leaves no trace. */
SDL_Color mb_glass(const theme_t *th);
void mb_video_pic(SDL_Renderer *r, const theme_t *th, const char *path, int x, int y, int w, int h, int prog,
                  SDL_Color mask);
/* media_page.c: the panel of an open album / artist / playlist, or of the focused video. */
void mp_draw(app_ctx_t *ctx, SDL_Renderer *r, const browse_view_t *v, int x, int y, int w, int max_h);
/* media_wall.c: the albums wall (cursor over cells, *scroll = first row in view). */
int  mw_cols(void);
void mw_clamp(int *sel, int *scroll, int cnt);
void mw_nav(input_action_t act, int *sel, int *scroll, int cnt);
void mw_draw(app_ctx_t *ctx, SDL_Renderer *r, const browse_view_t *v, int dx);
/* media_vthumb.c: a video's poster or last frame (NULL while loading / none); *w, *h its size. */
SDL_Texture *media_vthumb(SDL_Renderer *r, const char *path, int *w, int *h);
void         media_vthumb_shutdown(void);
/* media_browse.c / media_browse_files.c: shared navigation. */
void mb_jpath(char *out, size_t cap, const char *a, const char *b);
void mb_clamp_nav(int *sel, int *scroll, int cnt);
void mb_step_nav(input_action_t act, int *sel, int *scr, int cnt);
void mb_opened_player(void);   /* back from the player returns to the library */
int  mbf_active(int is_music, int folders_tab, char **cwd_out, char *root, size_t rcap);
int  mbf_scan(const char *cwd, const char *root, int is_music, fentry_t out[MAX_ITEMS]);
void mbf_on_action(app_ctx_t *ctx, browse_view_t *v, input_action_t act);
int  media_browse_rows(void);   /* rows per page (cursor paging, scroll clamp) */
void mb_draw_row(app_ctx_t *ctx, SDL_Renderer *r, int row, int x, int y, int w, int h, int foc, void *u);
void mb_draw_rail(const browse_view_t *v, SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int h);
void mb_draw_mini(SDL_Renderer *r, font_ctx_t *f, const theme_t *th);

/* '#' or 'A'..'Z' for a title (letter rail / L2 R2 jumps). */
char media_browse_letter(const char *title);
