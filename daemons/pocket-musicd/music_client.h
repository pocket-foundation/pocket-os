/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <stddef.h>

#define POCKET_MUSIC_SOCK_DEFAULT "/tmp/pocket-musicd.sock"
#define POCKET_MUSIC_MAX_TRACKS   5000   /* library cap (daemon + UI buffers grow on demand) */

typedef struct {
    int  playing;
    int  index;
    int  count;
    int  pos_sec;
    int  dur_sec;
    int  volume;
    int  queue;   /* 0 = library queue, 1 = folder queue (PLAYDIR) */
    int  gen;     /* bumps when the queue, the library or a like changes */
    int  more;    /* audio files past the library cap (not listed) */
    int  kind;    /* the current queue item: 0 = audio (played here), 1 = a video (the UI plays it) */
    int  vseq;    /* bumps each time a video item becomes the one to play: the UI starts it */
    int  miss;    /* bumps per queue item skipped because its file is gone */
    int  out;     /* 1 = the sound comes out of a browser (remote_out.h) */
    int  out_err; /* 1 = that browser waits for a tap, 2 = it can't play the file */
    int  out_lost;   /* bumps when the browser went away: paused, back on the handheld */
    int  out_vol;    /* that browser's own volume, 0..100 */
    int  shuffle, repeat;   /* -1 = an older daemon that does not say */
    char out_name[64];
    char title[128];
    char artist[128];
} music_status_t;

typedef struct {
    char title[128];
    char artist[128];
    char album[128];
    char folder[128];
    int  dur_sec;
    int  liked;   /* in liked songs */
    int  track;   /* tag track number, else from the file name; 0 = unknown */
    char albumartist[128];   /* tag album artist, "" = none */
    int  disc;    /* tag disc number, 0 = unknown */
    int  year;    /* tag year, 0 = unknown */
    int  video;   /* a video item of a mixed queue (Files folder, playlist): the UI plays it */
} music_track_t;

const char *music_sock_path(void);
int music_client_cmd(const char *cmd, char *resp, size_t resp_cap);
int music_client_status(music_status_t *out);
/* Sends cmd and returns the whole reply in a malloc'd, NUL-terminated buffer
 * (caller frees); NULL when the daemon is unreachable. */
char *music_client_cmd_alloc(const char *cmd, size_t *out_len);
int music_client_list(music_track_t *tracks, int max_tracks);          /* LIST: active queue */
int music_client_list_cmd(const char *cmd, music_track_t *tracks, int max_tracks); /* LIST or LIBLIST */
/* LIST / LIBLIST into a malloc'd array (caller frees *out); -1 = unreachable.
 * Line: dur|title|artist|album|folder|liked|track|disc|year|albumartist|video; artist,
 * album and albumartist may be empty (unknown); older daemons stop earlier. */
int music_client_list_alloc(const char *cmd, music_track_t **out);
/* PATH <gen> <l|q> <idx>: the file behind a library (l) / active queue (q) row
 * while the daemon's list generation is still `gen`. 0 = ok. */
int music_client_path(int gen, char kind, int idx, char *out, size_t cap);
