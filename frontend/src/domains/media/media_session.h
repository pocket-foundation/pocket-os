/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "music_client.h"
#include <SDL.h>
#include "core/screen.h"

typedef enum {
    MEDIA_TAB_MUSIC = 0,
    MEDIA_TAB_VIDEO = 1,
} media_tab_t;

typedef struct {
    int master_vol; /* 0..max_vol (default 80, max_vol default 150) */
    int music_vol;  /* 0..100 of master; 100 = "follow master". In-game mixer only, session-only (§6.7.1) */
    int game_vol;   /* 0..100, controlled by In-Game mixer (default 40% while music plays) */
    int max_vol;    /* 100..150, default 150 */
} audio_mixer_t;

#define MEDIA_EQ_BANDS      3    /* bass, mid, treble (pocket-musicd biquads) */
#define MEDIA_EQ_MAX_DB     12

typedef enum {
    DISP_ART = 0,
    DISP_ART_VIZ,
    DISP_VIZ,
    DISP_NONE,
    DISP_COUNT
} media_display_mode_t;

typedef enum {
    VIZ_PEAKS = 0,   /* five styles (user decision 2026-12-13): bars, skyline, terrain, two fun scenes */
    VIZ_HORIZON,
    VIZ_GRID,
    VIZ_LANTERNS,
    VIZ_MOON,
    VIZ_COUNT
} media_viz_style_t;

typedef enum {
    SLEEP_OFF = 0,
    SLEEP_15M,
    SLEEP_30M,
    SLEEP_60M,
    SLEEP_COUNT
} media_sleep_t;

typedef enum {
    REPEAT_OFF = 0,
    REPEAT_ALL,
    REPEAT_ONE,
    REPEAT_COUNT
} media_repeat_t;

typedef enum {
    PIC_FIT = 0,
    PIC_FILL,
    PIC_STRETCH,
    PIC_COUNT
} media_picture_t;

typedef struct {
    media_sleep_t   sleep_timer;
    int             shuffle;
    media_repeat_t  repeat;
    int             vspeed_idx;  /* video speed: 0..4 => 0.5x, 1.0x, 1.5x, 2.0x, 2.5x (music has none) */
    int             video_idx;   /* library index of the current video */
    int             video_playing;
    int             video_pos_sec;
    int             sub_idx;     /* 0=Off, 1=English, 2=Japanese */
    int             audio_idx;   /* 0=Japanese 2.0, 1=English 5.1, 2=Commentary */
    media_picture_t pic_mode;
} media_player_prefs_t;

/* Core session & mixer */
void                  media_session_sync(void);
void                  media_session_cmd(const char *cmd);
const music_status_t *media_session_status(void);
const music_track_t  *media_session_tracks(int *out_count);  /* the music library */
const music_track_t  *media_session_queue(int *out_count);   /* active queue: library, Files folder or a list */
int                   media_session_lib_index(void);         /* playing library index, -1 = folder queue / unknown */
int                   media_session_lib_more(void);          /* songs past the library cap (not listed) */
/* Make lib_idx[0..n) (library indices) the queue and play lib_idx[start]. The
 * whole library in order uses the library queue itself (LIBSELECT). */
void                  media_session_play_list(const int *lib_idx, int n, int start);
/* The same for playlist `pl`'s rows: an entry <= -2 is its video item at
 * position -2 - entry (mixed queue). */
void                  media_session_play_list_pl(const int *items, int n, int start, int pl);
void                  media_session_seek(int delta_sec);
void                  media_session_set_tab(media_tab_t tab);
media_tab_t           media_session_tab(void);
void                  media_session_set_browse(int browse);
int                   media_session_browse(void);
void                  media_session_set_from_browse(int v);
int                   media_session_from_browse(void);
int                   media_session_video_active(void);
int                   media_session_cur_video(void);
int                   media_session_now_stopped(void);   /* the current video is stopped (a stopped song is gone) */     /* the current item is a video (loaded, or a mixed queue parked on one) */
int                   media_session_video_busy(void);    /* video loaded, but frames cannot wake the loop: run at full rate */
int                   media_session_connected(void);     /* pocket-musicd answered the last status */
const char           *media_session_now_title(void);
int                   media_session_now_playing(void);
int                   media_session_has_track(void);
int                   media_session_has_video(void);
void                  media_session_toggle_active(void);
void                  media_stop_active(void);
void                  media_session_shutdown(void);
void                  media_music_play_file(const char *path);
void                  media_music_play_in_folder(const char *path); /* queue = that folder's audio + video */
/* Mixed queues: while a game runs, a video item is skipped (the music goes on). */
void                  media_session_set_hold(int on);
int                   media_session_held(void);   /* a game has the stream: no video starts */
const char           *media_session_take_toast(void);   /* one pending toast, NULL = none */
/* Music that comes out of a browser (media_remote.c, docs/web-companion.md). The
 * media keys work as always; use "HUSH", not "PAUSE", when only this device must fall silent. */
int                   media_remote_on(void);
const char           *media_remote_words(char *buf, int cap);   /* "playing on <browser>", or what it needs */
int                   media_remote_home(app_ctx_t *ctx);        /* R3: the sound back here, with a toast; 0 = it is here */
void                  media_remote_volume(int delta);           /* that browser's volume, percent */
void                  media_stop_here(void);                    /* media_stop_active(), but a browser plays on */
const audio_mixer_t  *media_mixer_get(void);
void                  media_mixer_adjust(int channel, int delta); /* 0=master, 1=music, 2=game */
void                  media_mixer_set_max_vol(int max_vol);
/* Music channel back to "follow master" (100 %): game start / quit / core stop (§6.7.1). */
void                  media_mixer_music_follow(void);
/* "follow master" / "85%" / "muted" for the music channel. */
const char           *media_mixer_music_label(char *buf, int cap);

/* 3-band EQ, applied and persisted by pocket-musicd; all bands 0 = bypass. */
int         media_eq_band(int band);              /* -12..+12 dB */
const char *media_eq_band_name(int band);         /* "bass" "mid" "treble" */
void        media_eq_adjust(int band, int delta); /* clamps, sends EQ to the daemon */
void        media_eq_reset(void);
int         media_eq_is_flat(void);

/* Playback quality (pocket-musicd PLAYBACK / XFADE / RGAIN, saved in music.conf):
 * crossfade off / 2 / 4 / 6 s (never inside an album played in order) and
 * ReplayGain off / track / album. Labels are shown as they are ("Off", "4 s"). */
int         media_xfade_sec(void);
void        media_xfade_cycle(void);
const char *media_xfade_label(void);
int         media_rgain_mode(void);               /* 0 off, 1 track, 2 album */
void        media_rgain_cycle(void);
const char *media_rgain_label(void);

/* Liked songs (stored by path in the daemon). */
void        media_like_set(int lib_idx, int on);  /* lib_idx -1 = the current track */

/* Playlists (media_playlists.c): .m3u8 files in <music>/playlists, sorted by
 * name, written by pocket-musicd. An item whose file is not in the library is
 * kept and listed as unavailable (index -1). */
int         media_playlist_count(void);
const char *media_playlist_name(int i);
const int  *media_playlist_tracks(int i, int *out_n);   /* library indices, playlist order, -1 = unavailable */
const char *media_playlist_missing(int i, int pos);     /* label of an unavailable item ("" = none) */
int         media_playlist_find(const char *name);      /* case ignored; -1 */
int         media_playlist_has(int i, int lib_idx);
/* Edits: 0 = ok, else a lower-case reason in err. src (what is added): "q" the
 * queue, "c" the current song, "i:<i,i,...>" library songs, "p:<path>" a file or
 * the audio files directly in a folder; NULL / "" = nothing. *added = items added. */
int  media_pl_new(const char *name, const char *src, int *added, char *err, size_t cap);
int  media_pl_add(const char *name, const char *src, int *added, char *err, size_t cap);
int  media_pl_remove(const char *name, int pos);
int  media_pl_move(const char *name, int from, int to);
int  media_pl_rename(const char *name, const char *to, char *err, size_t cap);
int  media_pl_delete(const char *name);   /* the .m3u8 only, never the songs */
int  media_pl_name_check(const char *name, char *why, size_t cap);   /* 0 = a valid name */
void media_pl_default_name(char *out, size_t cap);                  /* "playlist n", unused */
/* Edit the list that plays (Up Next): never a playlist file. 0 = ok. */
int  media_queue_move(int from, int to);
int  media_queue_remove(int pos);
/* A library song into Up Next: next = right after the current item, else at
 * the end. Nothing loaded: it plays. 0 = ok. */
int  media_queue_add(int lib_idx, int next);
int  media_queue_clear(void);   /* only the current item stays */

/* Cover art (media_artwork.c): embedded picture, else cover / folder / front /
 * album image in the track's folder; decoded off the render thread, cached on
 * disk per album. NULL while loading or when there is none: draw the
 * placeholder. size = MEDIA_ART_BIG (424 px, the player's cover), MEDIA_ART_MID or MEDIA_ART_THUMB (48 px). */
#define MEDIA_ART_BIG   424
#define MEDIA_ART_MID   208   /* the albums wall and the library panels */
#define MEDIA_ART_THUMB 48
struct SDL_Renderer;
struct SDL_Texture;
struct SDL_Texture *media_art_lib(struct SDL_Renderer *r, int lib_idx, int size);   /* a library row */
struct SDL_Texture *media_art_now(struct SDL_Renderer *r, int size);                /* the playing track */
int                 media_art_loading(void);   /* the playing track's cover is on its way: draw a plain surface, not the placeholder */
void                media_art_shutdown(void);   /* frees textures, stops the worker (before the renderer goes) */

/* Display Mode & Viz Style */
media_display_mode_t media_display_mode_get(void);
void                 media_display_mode_set(media_display_mode_t mode);
const char          *media_display_mode_name(media_display_mode_t mode);
media_viz_style_t    media_viz_style_get(void);
void                 media_viz_style_set(media_viz_style_t style);
const char          *media_viz_style_name(media_viz_style_t style);

/* Player prefs & video state */
const media_player_prefs_t *media_prefs_get(void);
void        media_sleep_cycle(void);
void        media_sleep_set(media_sleep_t s);
int         media_sleep_remaining_sec(void);
const char *media_sleep_label(media_sleep_t s);
int         media_liked_current(void);   /* the current song (videos have no favorite) */
void        media_liked_toggle(void);
void        media_shuffle_toggle(void);
void        media_repeat_cycle(void);
const char *media_repeat_label(media_repeat_t r);
void        media_speed_cycle(void);       /* video speed (music has none: user decision 2026-12-13) */
int         media_speed_cur(void);         /* the video speed step (0..4) */

int         media_video_count(void);
const char *media_video_title(int idx);
const char *media_video_meta(int idx);
int         media_video_dur(int idx);
void        media_video_select(int idx);
void        media_video_play_file(const char *path);
void        media_video_play_in_folder(const char *path); /* queue = that folder's audio + video */
/* Active video playlist (Files folder, else the library) for queue/next/prev. */
int         media_vq_count(void);
int         media_vq_index(void);
const char *media_vq_title(int idx);
const char *media_vq_meta(int idx);
void        media_vq_select(int idx);
void        media_video_toggle(void);
void        media_video_step(int delta);
/* Stopped state (§3.2.1): unloaded but still the current video. */
void        media_video_mark_stopped(int pos);
int         media_video_stopped(void);
void        media_video_forget_stopped(void);
void        media_video_clear(void);   /* music started: a stopped (non-queue) video is no longer current */
int         media_video_start_at(void);   /* where Play will start, seconds */
int         media_video_resume(void);     /* 1 started, 0 file gone */
const char *media_video_cur_path(void);   /* the current video's file ("" = none), loaded or stopped */
void        media_sub_cycle(void);
const char *media_sub_label(void);
void        media_audio_cycle(void);
const char *media_audio_label(void);
void        media_pic_cycle(void);
const char *media_pic_label(void);

/* Quick music view (media_quick.c): up next and the library's playlists, albums
 * and songs in a narrow panel that another screen draws over its own picture
 * (the in-game menu). It only chooses what plays; the host keeps its own
 * play / pause, skip and volume buttons. Left / Right change the list, Up /
 * Down move, A plays or opens, B steps back. */
void        media_quick_open(void);
void        media_quick_close(void);     /* frees its lists; safe when it is not open */
int         media_quick_active(void);
int         media_quick_on_action(app_ctx_t *ctx, input_action_t act);   /* 1 = closed (B at the top, Y) */
void        media_quick_render(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect box);
const char *media_quick_hint(void);

/* The media card (media_card.c): what plays and its previous / play / next keys,
 * the same in the Control Center and the in-game menu. Never focused.
 * media_card_action: 1 = the press was one of its buttons (X, L1 / R1, L2 / R2),
 * 2 = X with nothing loaded: the host opens the music list (media_quick_*).
 * media_card_sig changes when the card must be drawn again. */
void     media_card_draw(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect box, int list_open);
int      media_card_action(app_ctx_t *ctx, input_action_t act);
unsigned media_card_sig(void);
void     media_card_shutdown(void);   /* the cached cover, before the renderer goes */
/* Previous (-1), play / pause (0), next (+1) for the current song or video;
 * toast = say what happened. 1 = done. */
int      media_transport(app_ctx_t *ctx, int what, int toast);
