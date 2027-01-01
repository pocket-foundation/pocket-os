/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Playlist overlay (docs/ux/01-media-apps.md §2.5), one panel at a time over
 * the music library or Now Playing:
 *   song sheet   Y on a song: play next, add to queue, add to playlist…,
 *                favorite; in a playlist also move and remove from playlist
 *   options      X on a playlist (or inside it): play, shuffle, rename,
 *                delete playlist (liked songs: play, shuffle)
 *   picker       add to playlist: "new playlist…" first, then the playlists
 *   name         the shared keyboard (core/osk): new / rename / save queue
 *   confirm      delete playlist, cancel first; only the .m3u8 goes; or clear
 *                up next (Up Next's "clear" key): only the playing item stays
 * Input goes here first while media_plui_active(); the screen underneath is
 * drawn with focus suppressed. */

#include <SDL.h>
#include "core/screen.h"

/* Y on a library song (lib_idx >= 0) or a playlist item. playlist = the user
 * playlist the row is in (NULL = none), pos its position there. */
void media_plui_song(int lib_idx, const char *title, const char *playlist, int pos);
/* X on a playlist: playlist NULL = liked songs. tracks = its library indices
 * in order (-1 = unavailable, skipped when playing). */
void media_plui_options(const char *playlist, const int *tracks, int n);
/* The picker for src (media_pl_add's src: "q", "c", "i:..", "p:/path"); what =
 * the thing in words for the toast; single = its library index when it is one
 * song (marks playlists that have it), else -1. */
void media_plui_pick(const char *src, const char *what, int single);
/* The keyboard straight away: a new playlist with src (NULL = empty; opens it
 * in the library after), or "save queue as playlist" (src "q"). */
void media_plui_name_new(const char *src, const char *what);
void media_plui_confirm_clear(void);   /* "clear up next?", cancel first */

int         media_plui_active(void);
void        media_plui_close(void);
void        media_plui_on_action(app_ctx_t *ctx, input_action_t act);
void        media_plui_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *media_plui_hint(void);

/* media_pl_draw.c */
typedef enum { PLA_ADD, PLA_LIKE, PLA_MOVE, PLA_REMOVE, PLA_PLAY, PLA_SHUFFLE, PLA_RENAME, PLA_DELETE, PLA_NEXT, PLA_QUEUE, PLA_RESCAN } pl_action_t;
typedef struct {
    int         kind;          /* PLS_* */
    const char *title;
    const char *meta;          /* panel title right side, nullable */
    int         sel, n;
    const int  *acts;          /* PLS_SONG / PLS_OPTS: pl_action_t per row */
    int         liked;         /* favorite toggle state */
    int         single;        /* picker: library index to mark, -1 */
    int         confirm;       /* PLS_CONFIRM: 1 cancel, 2 the action */
    const char *name;          /* the playlist (confirm) */
    const char *body, *act;    /* PLS_CONFIRM: what happens, the action key's label */
} pl_view_t;
enum { PLS_NONE = 0, PLS_SONG, PLS_OPTS, PLS_PICK, PLS_NAME, PLS_CONFIRM };
void media_pl_draw(app_ctx_t *ctx, SDL_Renderer *r, const pl_view_t *v);
void md_pl(app_ctx_t *ctx, SDL_Renderer *r, const pl_view_t *v);   /* media_dots_pl.c: the new Console UI */
