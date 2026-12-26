/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Recent activity (REQ §13.5): one local history for games, music, videos,
 * books, comics and photos. One summary row per item (no duplicates); the
 * row moves to the top only on a meaningful start (launch, play, open), never
 * on a progress update. History only: removing or clearing rows never touches
 * the files, saves, bookmarks or reading positions themselves.
 * settings > lock & privacy > incognito pauses all recording. */

#include <stddef.h>
#include <time.h>

#define RECENTS_MAX 100
#define RECENTS_PATH_MAX 1024   /* x RECENTS_MAX rows: ~120 KB in all */

typedef enum {
    REC_GAME  = 1,
    REC_MUSIC = 2,
    REC_VIDEO = 3,
    REC_BOOK  = 4,   /* EPUB, PDF */
    REC_PHOTO = 5,   /* optional type: kept out of the "all" filter by default (§13.5) */
    REC_COMIC = 6,   /* CBZ / CBR handed to the reader (recorded as a book open) */
} rec_cat_t;
#define REC_CAT_LAST REC_COMIC

#define RECENTS_PROG_NONE  (-1)   /* no position known */
#define RECENTS_PROG_DONE  1000   /* finished: leaves "continue", stays in history */

typedef struct {
    rec_cat_t cat;
    char      title[64];
    char      sub[80];
    char      path[RECENTS_PATH_MAX];   /* real file paths are kept whole up to 1023 bytes */
    time_t    ts;
    int       prog;   /* permille 0..1000, RECENTS_PROG_NONE = unknown */
} recent_item_t;

/* Record an opened item (deduplicates by cat + path, else cat + title, moves it
 * to the top, persists). No-op while incognito. */
void                 recents_add(rec_cat_t cat, const char *title, const char *sub, const char *path);
/* Progress snapshot of an item already in the history (by path): updates its
 * position only, never its order or time. No-op while incognito. */
void                 recents_progress(rec_cat_t cat, const char *path, int permille);
const recent_item_t *recents_list(int *out_count);
/* Music and video count only when played from their library folders
 * (POCKET_MUSIC_DIR / POCKET_VIDEO_DIR; user decision 2026-12-13): opened from
 * Files, a server or anywhere else they are never recorded. An empty path (a
 * library pick by index) and every other category pass; no library env (desktop): all pass. */
int                  recents_in_library(rec_cat_t cat, const char *path);
void                 recents_fmt_when(time_t ts, char *buf, size_t cap);

/* History management (never deletes files, saves or bookmarks). */
void recents_remove(int idx);          /* index into recents_list() */
void recents_clear(int cat);           /* 0 = everything, else one rec_cat_t */
/* "clear history" in settings: everything here, and what other parts remember
 * about use (play time), each through the one function it registers. */
void recents_forget(void);
void recents_on_forget(void (*fn)(void));
int  recents_paused(void);             /* incognito on: nothing is recorded */
/* Bumps on every change (add, progress, remove, clear): cheap cache key. */
unsigned recents_rev(void);
/* Bumps on recents_clear(0) only: Search drops its recent queries then. */
unsigned recents_clear_gen(void);

/* 1 = the user is done with it (a finished game, not played since): the owner of the
 * category says so, home stops offering it as something to continue. */
typedef int (*recents_done_fn)(const recent_item_t *it);
void                recents_set_done(rec_cat_t cat, recents_done_fn fn);
int                 recents_done(const recent_item_t *it);

/* Picture for an item (game cover, album art, video thumbnail), supplied per
 * category by the domain that owns it (registered at start-up) so home never
 * includes a domain. NULL = none
 * (draw the category icon). The texture belongs to the provider's cache:
 * use it in this frame only. */
struct SDL_Renderer;
struct SDL_Texture;
typedef struct SDL_Texture *(*recents_art_fn)(struct SDL_Renderer *r, const recent_item_t *it);
void                recents_set_art(rec_cat_t cat, recents_art_fn fn);
struct SDL_Texture *recents_art(struct SDL_Renderer *r, const recent_item_t *it);
