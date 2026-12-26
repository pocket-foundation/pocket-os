/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#define MEDIA_MAX_VIDEOS 64     /* a Files folder played as a video list (media_video.c fallback) */
#define MEDIA_LIB_VIDEOS 2000   /* the video library: grown on demand up to this; the rest is counted */
#define MEDIA_LIB_DEPTH  6      /* folder levels under the video root */

void        media_lib_scan_videos(void);
void        media_lib_rescan_videos(void);   /* forget the list and scan again */
int         media_lib_is_video(const char *name);   /* by extension: mp4 mkv avi webm mov */
int         media_lib_video_count(void);
int         media_lib_video_more(void);      /* videos past MEDIA_LIB_VIDEOS (not listed) */
const char *media_lib_video_title(int idx);
const char *media_lib_video_meta(int idx);
const char *media_lib_video_path(int idx);
int         media_lib_video_dur(int idx);
/* Watched part from recent activity (permille 1..999), -1 = none / finished. */
int         media_lib_video_prog(int idx);
/* "not finished": library indices of videos stopped part way, newest first. */
int         media_lib_unfinished(int *map, int max);
void media_meta_caps(char *meta);   /* "folder \xC2\xB7 mkv" -> "folder \xC2\xB7 MKV" */

