/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Cover-art internals shared by media_artwork.c (texture cache, worker
 * thread, public API in media_session.h) and media_artwork_load.c (the job a
 * worker runs: find, decode, downscale, disk cache). */

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint64_t key;     /* album identity (album artist + album), or artist + title for a single */
    int      size;    /* MEDIA_ART_BIG / MEDIA_ART_MID / MEDIA_ART_THUMB */
    int      gen;     /* daemon list generation the index belongs to */
    char     kind;    /* 'l' library row, 'q' active queue row */
    int      idx;
} art_req_t;

enum { ART_READY = 0, ART_NONE, ART_RETRY };

typedef struct {
    uint64_t       key;
    int            size;
    int            status;   /* ART_* */
    unsigned char *rgb;      /* size x size x 3 when ART_READY (malloc'd) */
} art_res_t;

/* Runs on the worker thread. cache_dir "" = no disk cache (snapshot mode).
 * Asks pocket-musicd for the file, then: disk cache -> embedded picture ->
 * cover/folder/front/album image in the file's folder. One decode writes both
 * sizes to the disk cache, so the album list and Now Playing share it. */
void art_job(const art_req_t *q, art_res_t *res, const char *cache_dir);
