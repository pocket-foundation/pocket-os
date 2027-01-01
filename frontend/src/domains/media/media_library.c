/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "domains/media/media_library.h"
#include "folder_scan.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include "core/home_data.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/recents.h"
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

void media_meta_caps(char *meta) {
    char *t = strstr(meta, "\xC2\xB7 ");
    for (char *n; t && (n = strstr(t + 1, "\xC2\xB7 "));) t = n;
    if (t && strcmp(t + 3, "Video") != 0) for (t += 3; *t; ++t) if (*t >= 'a' && *t <= 'z') *t = (char)(*t - 32);
}

/* One malloc'd block per video (path, title, meta back to back): ~150 bytes
 * a video instead of a fixed 770, and the list grows as the scan finds more. */
typedef struct {
    char *title, *meta, *path;
    int   dur_sec, prog;
} video_item_t;

static video_item_t *g_vids;
static int           g_vid_count, g_vid_cap, g_vid_more, g_vid_loaded;
static unsigned      g_prog_rev = (unsigned)-1;

int media_lib_is_video(const char *name) { return folder_video_ext(name); }   /* one list with pocket-musicd */

static int cmp_vid(const void *a, const void *b) {
    return strcasecmp(((const video_item_t *)a)->title, ((const video_item_t *)b)->title);
}

static void clear_vids(void) {
    for (int i = 0; i < g_vid_count; ++i) free(g_vids[i].path);
    g_vid_count = g_vid_more = 0;
    g_prog_rev = (unsigned)-1;
}

static int add_vid(const char *path, const char *title, const char *meta, int dur) {
    if (g_vid_count >= MEDIA_LIB_VIDEOS) { g_vid_more++; return -1; }
    if (g_vid_count == g_vid_cap) {
        int cap = g_vid_cap ? g_vid_cap * 2 : 64;
        video_item_t *n = realloc(g_vids, (size_t)cap * sizeof(*n));
        if (!n) return -1;
        g_vids = n; g_vid_cap = cap;
    }
    size_t lp = strlen(path) + 1, lt = strlen(title) + 1, lm = strlen(meta) + 1;
    char *b = malloc(lp + lt + lm);
    if (!b) return -1;
    video_item_t *v = &g_vids[g_vid_count++];
    v->path = memcpy(b, path, lp); v->title = memcpy(b + lp, title, lt); v->meta = memcpy(b + lp + lt, meta, lm);
    v->dur_sec = dur; v->prog = -1;   /* mpv reports the real duration once playback starts */
    return 0;
}

static void scan_dir(const char *dir, const char *folder_lbl, int depth) {
    if (depth < 0) return;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char full[512];
        snprintf(full, sizeof(full), "%.320s/%.180s", dir, ent->d_name);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (!prefs_hide_entry(dir, ent->d_name, 1)) scan_dir(full, ent->d_name, depth - 1);
        } else if (S_ISREG(st.st_mode) && media_lib_is_video(ent->d_name)) {
            char title[128], meta[128];
            snprintf(title, sizeof(title), "%.127s", ent->d_name);
            char *dot = strrchr(title, '.');
            const char *ext = dot ? (dot + 1) : "video";
            if (dot && dot != title) *dot = '\0';
            snprintf(meta, sizeof(meta), "%.80s \xC2\xB7 %.16s", folder_lbl, ext); media_meta_caps(meta);
            add_vid(full, title, meta, 0);
        }
    }
    closedir(d);
}

void media_lib_rescan_videos(void) { g_vid_loaded = 0; media_lib_scan_videos(); }

void media_lib_scan_videos(void) {
    if (g_vid_loaded) return;
    g_vid_loaded = 1;
    clear_vids();

    const char *env = getenv("POCKET_VIDEO_DIR");
    const char *roots[3] = {env, "/mnt/external2/tv", "/mnt/ROMS/Videos"};
    /* Snapshot mode (scripts/snapshot-ui.sh) must never list the host's media. */
    int nroots = dev_snapshot_active() ? 1 : 3;
    for (int i = 0; i < nroots && g_vid_count == 0; ++i) {
        if (roots[i] && roots[i][0]) scan_dir(roots[i], "videos", MEDIA_LIB_DEPTH);
    }
    if (g_vid_count > 1) qsort(g_vids, (size_t)g_vid_count, sizeof(video_item_t), cmp_vid);

    home_fact_set(HOME_VIDEOS, g_vid_count);
    if (g_vid_count == 0 && getenv("POCKET_DEMO") && getenv("POCKET_DEMO")[0] &&
        strcmp(getenv("POCKET_DEMO"), "0") != 0) {
        add_vid("", "Akira (1988)", "1024x768 4:3 \xC2\xB7 mkv", 7440);
        add_vid("", "Cowboy Bebop Ep. 1", "1024x768 4:3 \xC2\xB7 mkv", 1465);
        add_vid("", "Ghost in the Shell", "1024x768 4:3 \xC2\xB7 mkv", 4980);
    }
}

int media_lib_video_count(void) { media_lib_scan_videos(); return g_vid_count; }
int media_lib_video_more(void)  { media_lib_scan_videos(); return g_vid_more; }

static int clamp_v(int idx) {
    media_lib_scan_videos();
    if (g_vid_count <= 0) return -1;
    if (idx < 0) return 0;
    if (idx >= g_vid_count) return g_vid_count - 1;
    return idx;
}

const char *media_lib_video_title(int idx) {
    int i = clamp_v(idx);
    return i >= 0 ? g_vids[i].title : "";
}
const char *media_lib_video_meta(int idx) {
    int i = clamp_v(idx);
    return i >= 0 ? g_vids[i].meta : "";
}
const char *media_lib_video_path(int idx) {
    int i = clamp_v(idx);
    return i >= 0 ? g_vids[i].path : "";
}
int media_lib_video_dur(int idx) {
    int i = clamp_v(idx);
    return i >= 0 ? g_vids[i].dur_sec : 0;
}

/* Progress from recent activity, matched by path; refreshed when the history changes. */
static void sync_prog(void) {
    media_lib_scan_videos();
    if (g_prog_rev == recents_rev()) return;
    g_prog_rev = recents_rev();
    for (int i = 0; i < g_vid_count; ++i) g_vids[i].prog = -1;
    int n = 0;
    const recent_item_t *it = recents_list(&n);
    for (int k = 0; k < n; ++k) {
        if (it[k].cat != REC_VIDEO || !it[k].path[0] || it[k].prog <= 0 || it[k].prog >= RECENTS_PROG_DONE) continue;
        for (int i = 0; i < g_vid_count; ++i)
            if (g_vids[i].prog < 0 && strcmp(g_vids[i].path, it[k].path) == 0) { g_vids[i].prog = it[k].prog; break; }
    }
}

int media_lib_video_prog(int idx) {
    sync_prog();
    return (idx >= 0 && idx < g_vid_count) ? g_vids[idx].prog : -1;
}

int media_lib_unfinished(int *map, int max) {
    sync_prog();
    int n = 0, cnt = 0;
    const recent_item_t *it = recents_list(&cnt);
    for (int k = 0; k < cnt && n < max; ++k) {   /* history order: newest first */
        if (it[k].cat != REC_VIDEO || !it[k].path[0] || it[k].prog <= 0 || it[k].prog >= RECENTS_PROG_DONE) continue;
        for (int i = 0; i < g_vid_count; ++i)
            if (strcmp(g_vids[i].path, it[k].path) == 0) { map[n++] = i; break; }
    }
    return n;
}
