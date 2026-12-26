/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>

void video_player_play(const char *path, int vol_percent);
void video_player_toggle_pause(void);
void video_player_seek(int delta_sec);
void video_player_cycle_sub(void);
void video_player_cycle_audio(void);
void video_player_set_vol(int vol_percent);
void video_player_set_speed(double rate);
void video_player_set_picture(int mode);
void video_player_set_loop(int loop_one);
void video_player_stop_playback(void);
int  video_player_take_eof(void);   /* 1 = end of file, 2 = the file could not play; cleared on read */
int  video_player_take_loaded(void);   /* the file loaded (it plays) since the last call */
const char *video_player_sub_label(void);
const char *video_player_audio_label(void);
void video_player_stop(void);
void video_player_reload_audio(void);   /* output route changed: ao-reload */
int  video_player_active(void);
void video_player_get_time(int *pos_sec, int *dur_sec);
void video_player_render(SDL_Renderer *r, int x, int y, int w, int h);
/* 1 = every new frame pushes an SDL user event: the UI loop may sleep between frames. */
int  video_player_event_driven(void);

/* Audio and subtitle tracks (embedded + sidecar files with the video's base
 * name in the same folder). Choices, subtitle delay / size / position are
 * remembered per video (video_store.c). */
enum { VIDEO_TRACK_AUDIO = 0, VIDEO_TRACK_SUB = 1 };
#define VIDEO_TRACK_MAX 24
typedef struct {
    int  id;           /* mpv track id */
    int  selected;
    int  external;     /* a sidecar file */
    char label[64];    /* lowercase language name, else "track 3" */
    char detail[112];  /* title · codec · channels · external file name */
} video_track_t;
int  video_player_tracks(int type, video_track_t *out, int max);
void video_player_select_track(int type, int id);   /* subtitles: id 0 = off */

#define VIDEO_SUB_SIZES     3      /* small, medium, large */
#define VIDEO_SUB_POSITIONS 3      /* bottom, raised, higher */
#define VIDEO_SUB_DELAY_MAX 5000   /* ms either way, 100 ms steps */
int         video_player_sub_size(void);
void        video_player_sub_size_set(int idx);
const char *video_sub_size_name(int idx);
int         video_player_sub_pos(void);
void        video_player_sub_pos_set(int idx);
const char *video_sub_pos_name(int idx);
int         video_player_sub_delay_ms(void);
void        video_player_sub_delay_set(int ms);   /* clamped to +-VIDEO_SUB_DELAY_MAX */
void        video_player_tracks_commit(void);     /* write changed choices now (sheet closed) */

/* Info sheet (video_info.c): raw mpv strings, asked for once (async) when the
 * sheet opens; "" until the reply lands or when unknown. gen bumps per reply. */
enum { VI_TITLE, VI_FILENAME, VI_PATH, VI_FORMAT, VI_DUR, VI_SIZE, VI_W, VI_H, VI_FPS, VI_VCODEC, VI_PROFILE,
       VI_PIXFMT, VI_DECODER, VI_VBITRATE, VI_ACODEC, VI_ACH, VI_ARATE, VI_ABITRATE, VI_COUNT };
void        video_player_info_request(void);
const char *video_player_info(int key);
unsigned    video_player_info_gen(void);

/* 1 once per file when playback on this device cannot keep up (measured
 * dropped frames over the first 10 s, or a format known to be too heavy). */
int  video_player_take_stutter(void);
