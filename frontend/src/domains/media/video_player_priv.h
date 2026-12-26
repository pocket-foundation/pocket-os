/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Internal seams of the libmpv video player, shared by video_player.c
 * (handle, transport, render), video_perf.c (A133P decode profile, render
 * box, stutter check) and video_tracks.c / video_store.c (audio and subtitle
 * tracks, subtitle style, per-video memory). Not for use outside media. */

#include <SDL.h>
#include <mpv/client.h>

mpv_handle *vp_mpv(void);   /* NULL until the first video, or after a failed init */
int         vp_active(void);

/* video_perf.c */
void vp_perf_options(mpv_handle *m);           /* before mpv_initialize() */
void vp_perf_file_start(const char *path);      /* loadfile issued */
void vp_perf_event(const mpv_event *ev);       /* FILE_LOADED, SEEK, PLAYBACK_RESTART */
void vp_perf_box(int w, int h, int pic_mode);  /* render target size: scales in mpv's filter thread */
void vp_perf_tick(void);                       /* once per rendered UI frame */
void vp_perf_stat(int fresh, int w, int h);    /* profiler on: new frames, gaps, drops a second */

/* video_props.c: per-frame values, observed (a synchronous read waits for
 * mpv's core lock: 5-20 ms a call during playback). */
void vp_props_observe(mpv_handle *m);           /* after mpv_initialize() */
void vp_props_event(const mpv_event *ev);       /* every event drained */
void vp_props_out_size(int *w, int *h);         /* scaled frame (video-out-params), 0 = not known */
int  vp_props_core_idle(void);                  /* paused or buffering */
void vp_props_file_start(void);                 /* loadfile issued: older ends are stale */
int  vp_props_take_eof(void);                   /* this file ended since the last call: 1 = end, 2 = could not play */
int  vp_props_time(int *pos_sec, int *dur_sec); /* fills what is known; 1 = position known */

/* video_info.c: GET_PROPERTY replies for the info sheet */
void vp_info_event(const mpv_event *ev);

/* video_tracks.c */
void vp_tracks_observe(mpv_handle *m);         /* after mpv_initialize() */
void vp_tracks_file_start(const char *path);   /* before loadfile: recall this video's choices */
void vp_tracks_event(const mpv_event *ev);     /* FILE_LOADED applies them; property changes */
void vp_tracks_stop(void);                     /* the file goes away: write pending choices */

/* video_store.c: one line per video in <prefs>/video_tracks.tsv (most recent
 * first, bounded) plus a "*" line with the last subtitle size / position as
 * the default for videos never adjusted. aid/sid: -1 = never chosen, sid 0 =
 * off. sub_ext = file name of a chosen external subtitle (ids shift when a
 * sidecar is added). */
typedef struct {
    int  aid, sid, delay_ms, size, pos;
    char sub_ext[128];
} vp_choice_t;
void vp_store_load(const char *path, vp_choice_t *out);   /* defaults when unknown */
void vp_store_save(const char *path, const vp_choice_t *c);

/* Thumbnails for recent activity (video_thumb.c). */
void         vt_reset(void);                                         /* a new file loads */
void         vt_grab(const void *bgra, int w, int h, int pitch);     /* a frame was drawn */
time_t       vp_last_here(const char *path);                         /* last shown on this screen, 0 = not known */
void         vt_save(const char *path);                              /* playback position saved */
/* A video's picture as malloc'd ARGB (poster next to the file, else the saved frame); thread-safe. */
uint32_t    *vt_pixels(const char *path, int *w, int *h);
unsigned     vt_saved_gen(void);                                     /* bumps when a frame is saved */
void         vt_shutdown(void);                                      /* before the renderer goes */
SDL_Texture *video_thumb_tex(SDL_Renderer *r, const char *path);     /* poster, else last frame; NULL = none */

