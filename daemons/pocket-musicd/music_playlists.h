/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* pocket-musicd playlists: the .m3u / .m3u8 files in <music>/playlists/
 * (on the device /mnt/SD1/musics/playlists, on the SD card). Every line is
 * kept, also a file that is not in the library (gone, or on a card that is
 * out): it lists as unavailable and is never dropped silently.
 *
 * Edits (create, add, remove, move, rename, delete) write the whole file
 * again, atomically (<file>.tmp + rename), as UTF-8 .m3u8: #EXTM3U, then per
 * item #EXTINF:<seconds>,<artist> - <title> and the path, relative to the
 * playlists folder when the file is inside the music folder ("../Album/01
 * Song.mp3"), else absolute. A .m3u file keeps its name. Delete removes the
 * playlist file only, never a music file. Each edit rescans the folder. */

#include <stddef.h>

#define PL_MAX_LISTS 200
#define PL_MAX_ITEMS 2000   /* per playlist: an add past that adds what fits */
#define PL_NAME_MAX  40     /* characters (UTF-8 code points) */
#define PL_VIDEO     (-2)   /* pl_item_t.lib of a video file that is there: it plays in the UI */

typedef struct {
    char *path;   /* normalised absolute path (or the line as written: a URL) */
    char *info;   /* #EXTINF text after the comma, NULL = none */
    int   secs;   /* #EXTINF seconds, -1 = unknown */
    int   lib;    /* library index, -1 = not in the library (unavailable), PL_VIDEO = a video file */
} pl_item_t;

typedef struct {
    char       name[128];   /* file name without the extension */
    char       file[256];   /* file name in the playlists folder */
    pl_item_t *it;
    int        n;
    int        more;        /* the file has more than PL_MAX_ITEMS: shown cut, never rewritten */
} playlist_t;

/* The library, seen from here: find() maps a normalised path to a library
 * index (-1 = none); describe() gives a library track's #EXTINF text + length. */
typedef struct {
    int  (*find)(const char *path);
    void (*describe)(int lib, char *info, size_t cap, int *secs);
} pl_lib_t;

enum { PL_OK = 0, PL_ERR_NAME = -1, PL_ERR_EXISTS = -2, PL_ERR_NONE = -3, PL_ERR_IO = -4, PL_ERR_FULL = -5,
       PL_ERR_RANGE = -6 };

/* Rescan <music_dir>/playlists (sorted by name, case ignored). Remembers both
 * arguments for the rescans after edits. */
void              pl_scan(const char *music_dir, const pl_lib_t *lib);
int               pl_count(void);
const playlist_t *pl_get(int i);
int               pl_find(const char *name);        /* by name, case ignored; -1 */
int               pl_name_ok(const char *name);     /* 1 = a valid new name */

/* paths: absolute file paths, in order. *added (nullable) = items written. */
int pl_create(const char *name, const char *const *paths, int n, int *added);
int pl_add(const char *name, const char *const *paths, int n, int *added);
int pl_remove(const char *name, int pos);
int pl_move(const char *name, int from, int to);
int pl_rename(const char *name, const char *to);
int pl_delete(const char *name);
const char *pl_err_word(int rc);   /* "name", "exists", "none", "io", "full", "range" */
