/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Media-domain internals shared by media_session.c (music, mixer, prefs) and
 * media_video.c (video playlist + transport). Not a public seam. */
#include "domains/media/media_session.h"

media_player_prefs_t *media_prefs_rw(void);
int  media_sw_master(void);      /* software master level for libmpv (see media_mixer_adjust) */
void media_video_poll(void);     /* per-sync: playback time + end-of-file handling */
/* Leaving the video player pauses a playing video; showing the player again
 * resumes it from the same spot (user decision 2026-12-13). */
void media_video_pause_on_leave(void);
void media_video_resume_on_return(void);

void media_remote_sync(const music_status_t *st);   /* per status: the browser that plays (media_remote.c) */

/* media_session.c <-> media_music_lists.c (EQ, likes, playlists, list queue). */
int            media_demo(void);              /* POCKET_DEMO mock data allowed */
music_track_t *media_lib_rw(int *n);          /* the library copy */
music_track_t *media_queue_rw(int *n);        /* folder / list queue copy (n = 0 when the library is the queue) */
void           media_lists_refresh(void);     /* refetch PLAYLISTS after the daemon's lists changed */
void           media_eq_pull(void);           /* read the daemon's saved EQ once it answers */
int            media_list_lib_index(int qpos, int qlen);   /* list queue position -> library index, -1 */

/* Mixed queues (media_mixed.c <-> media_video.c, docs/ux/01-media-apps.md §4):
 * pocket-musicd's queue may hold videos; the UI plays them in libmpv. */
void media_mq_sync(const music_status_t *st);   /* per status: start / leave a queued video */
int  media_mq_open_dir(const char *path);       /* PLAYDIR mixed from `path`; 0 = done, -1 = fall back */
int  media_video_queued(void);                  /* the loaded video is a queue item */
void media_video_relocate(void);                /* after a library scan: video_idx follows the current file */
int  media_video_loaded(const char *path);      /* that file is loaded and not stopped */
void media_video_start_queued(const char *path, const char *title, const char *folder);
void media_video_queue_left(void);              /* the daemon moved off the video */
void media_video_park_queued(const char *path, const char *title, const char *folder);   /* current, stopped */
int  media_mq_reacquire(void);                  /* daemon released and nothing holds the output: ACQUIRE; 1 = retry */
void media_mq_toast(const char *msg);           /* shown by the shell (media_session_take_toast) */
