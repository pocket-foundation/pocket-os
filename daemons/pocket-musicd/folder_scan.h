/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* One-folder playlist builder shared by pocket-musicd (PLAYDIR) and the UI's
 * video playlist, so "next" follows exactly what the Files browser showed.
 * Lists only the regular files directly inside one folder (never recursive). */

#define FOLDER_NAME_MAX  256
#define FOLDER_SCAN_CAP  1024   /* files considered per folder (transient heap) */

/* 1 = a video file by extension (mp4 mkv avi webm mov): the video library, the
 * mixed audio + video queues (PLAYDIR mixed, playlists) and the UI share it. */
int folder_video_ext(const char *name);

/* Natural, case-insensitive name order ("track 2" < "track 10"), as in Files. */
int folder_name_cmp(const char *a, const char *b);

/* Fill out[0..max) with the names in `dir` that `accept` takes, ordered like
 * Files' "file sort order" (sort 0 = name, 1 = newest first, 2 = largest
 * first; ties by name), skipping dot-files unless show_hidden. With more than
 * `max` matches, a window of `max` that contains `pick` is kept. Returns the
 * count (-1 when the folder can't be opened); *pick_idx is pick's index in
 * out, or -1 when pick isn't listed. */
int folder_scan(const char *dir, const char *pick, int sort, int show_hidden,
                int (*accept)(const char *name), char (*out)[FOLDER_NAME_MAX], int max, int *pick_idx);
