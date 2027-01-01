/* SPDX-License-Identifier: AGPL-3.0-only */
/* Video half of the media session: the library list, the active playlist
 * (library; a Files folder or a playlist is pocket-musicd's mixed queue, see
 * media_mixed.c, and this folder list is only its fallback) and the libmpv
 * transport. Split from media_session.c (file size budget). */
#include "core/prefs.h"
#include "core/recents.h"
#include "domains/media/media_dots.h"
#include "domains/media/media_session.h"
#include "domains/media/media_session_priv.h"
#include "domains/media/media_library.h"
#include "domains/media/video_player.h"
#include "folder_scan.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static char g_custom_vid_title[128] = {0}, g_custom_vid_meta[128] = {0};
static int  g_use_custom_vid = 0, g_live_vid_dur = 0;

/* Folder playlist: names only (bounded, MEDIA_MAX_VIDEOS); titles/meta derive on demand. */
static char g_vq_dir[1024];
static char g_vq_names[MEDIA_MAX_VIDEOS][FOLDER_NAME_MAX];
static int  g_vq_on = 0, g_vq_count = 0, g_vq_idx = 0;

/* Stopped state (docs/ux/01-media-apps.md §3.2.1): the file is unloaded but stays
 * the current item, so Play can start it again (mpv resumes from its watch-later). */
static char g_cur_path[1300];
static int  g_cur_custom, g_stopped, g_stop_at;
/* The video is an item of pocket-musicd's queue (a mixed folder / playlist):
 * next, prev, Up Next and its end go through the daemon. */
static int  g_mq_on;
/* Items in a row that could not play, while the queue moves on by itself: with
 * repeat or shuffle a queue of broken videos would otherwise load them in a
 * loop. Ends at a file that loads, a song, or a start the user asked for. */
static int  g_fails, g_auto;
/* Paused because the player was left (B to the library, Home, another app):
 * the next time the player shows, it plays on from the same spot. */
static int  g_left_paused;

int media_video_queued(void) { return g_mq_on; }

/* End of file, or a file that could not play (2: one toast per run, never
 * "playing" forever): the next item of a mixed queue (until every item failed
 * once in a row); a library / folder list goes on at its end only; otherwise
 * stopped at 00:00. */
void media_video_poll(void) {
    media_player_prefs_t *p = media_prefs_rw();
    if (video_player_active()) video_player_get_time(&p->video_pos_sec, &g_live_vid_dur);
    if (video_player_take_loaded()) g_fails = 0;
    int end = video_player_take_eof();
    if (end) {
        int i = media_vq_index(), c = media_vq_count(), err = end == 2;
        if (err && g_fails++ == 0) media_mq_toast("Can't play this video");
        if (!err) g_fails = 0;
        if (g_mq_on && (p->repeat != REPEAT_OFF || p->shuffle || i + 1 < c) && g_fails < c) {
            g_auto = 1; media_session_cmd("NEXT"); g_auto = 0;   /* the next item, any kind */
        } else if (!err && !g_mq_on && (p->repeat == REPEAT_ALL || (p->repeat == REPEAT_OFF && i + 1 < c))) media_video_step(+1);
        else {   /* end of the list: stopped, parked at 00:00 (Play starts it from the beginning) */
            media_video_mark_stopped(0);
            p->video_playing = 0;
            p->video_pos_sec = 0;
            video_player_stop();
        }
    }
}

int         media_video_count(void)    { return media_lib_video_count(); }
const char *media_video_title(int idx) { return (idx < 0 && g_use_custom_vid) ? g_custom_vid_title : media_lib_video_title(idx < 0 ? media_prefs_get()->video_idx : idx); }
const char *media_video_meta(int idx)  { return (idx < 0 && g_use_custom_vid) ? g_custom_vid_meta  : media_lib_video_meta(idx < 0 ? media_prefs_get()->video_idx : idx); }
int         media_video_dur(int idx)   { return (idx < 0 && g_live_vid_dur > 0) ? g_live_vid_dur : media_lib_video_dur(idx < 0 ? media_prefs_get()->video_idx : idx); }

/* A video takes over: the song is stopped and unloaded, so it is not back on Home
 * when the video ends (user decision 2026-12-24). A video of the daemon's own
 * queue only pauses: a stop would lose the queue's place. Not media_session_cmd("STOP"):
 * that stops the video too. */
static void end_music(void) {
    if (!g_mq_on && media_session_has_track() && music_client_cmd("STOP", NULL, 0) == 0) media_session_sync();
    else media_session_cmd("PAUSE");
}
static void start_video_path(const char *path, int custom) {
    media_player_prefs_t *p = media_prefs_rw();
    if (path != g_cur_path) snprintf(g_cur_path, sizeof(g_cur_path), "%s", path);
    g_cur_custom = custom; g_stopped = 0; g_left_paused = 0;
    if (!g_auto) g_fails = 0;   /* the user's pick: it gets its own chances */
    g_use_custom_vid = custom; g_live_vid_dur = 0;
    p->video_pos_sec = 0; p->video_playing = 1;
    media_session_set_tab(MEDIA_TAB_VIDEO);
    end_music();
    video_player_play(path, media_sw_master());
    /* A Files -> network stream is a one-time localhost bridge URL: not worth keeping in Recent. */
    if (strncmp(path, "http://127.0.0.1:", 17) != 0) recents_add(REC_VIDEO, media_video_title(-1), media_video_meta(-1), path);
}
/* Opening the video that is already loaded from the same list just shows its
 * player: no restart (a different list starts it again with that list). */
static int is_loaded(const char *path) {
    return path && video_player_active() && !g_stopped && strcmp(g_cur_path, path) == 0;
}
int media_video_loaded(const char *path) { return is_loaded(path); }

/* The library was scanned again: find the current video's new place in it. */
void media_video_relocate(void) {
    if (g_vq_on || g_mq_on || g_use_custom_vid || !g_cur_path[0]) return;
    for (int i = 0; i < media_video_count(); ++i) {
        const char *p = media_lib_video_path(i);
        if (p && strcmp(p, g_cur_path) == 0) { media_prefs_rw()->video_idx = i; return; }
    }
}

void media_video_select(int idx) {   /* from the library: the library is the playlist again */
    media_player_prefs_t *p = media_prefs_rw();
    int cnt = media_video_count(); if (cnt <= 0) { p->video_playing = 0; p->video_pos_sec = 0; return; }
    if (!g_vq_on && !g_mq_on && !g_use_custom_vid && idx >= 0 && idx < cnt && is_loaded(media_lib_video_path(idx))) {
        media_session_set_tab(MEDIA_TAB_VIDEO);
        return;
    }
    g_vq_on = 0; g_mq_on = 0;
    p->video_idx = clampi(idx, 0, cnt - 1);
    start_video_path(media_lib_video_path(p->video_idx), 0);
}
static void set_custom_labels(const char *name, const char *meta) {
    snprintf(g_custom_vid_title, sizeof(g_custom_vid_title), "%.127s", name);
    char *dot = strrchr(g_custom_vid_title, '.'); if (dot && dot != g_custom_vid_title) *dot = '\0';
    snprintf(g_custom_vid_meta, sizeof(g_custom_vid_meta), "%.127s", meta);
}
void media_video_play_file(const char *path) {
    if (!path || !path[0]) return;
    const char *slash = strrchr(path, '/'), *base = slash ? slash + 1 : path;
    if (!g_vq_on && !g_mq_on && g_cur_custom && is_loaded(path)) { media_session_set_tab(MEDIA_TAB_VIDEO); return; }
    g_vq_on = 0; g_mq_on = 0;
    char dec[256];
    int net = !strncmp(path, "http://", 7);
    if (net) {   /* stream URL: show "Test Pattern", not "Test%20Pattern" */
        size_t o = 0;
        for (const char *c = base; *c && o + 1 < sizeof(dec); ++c) {
            unsigned h;
            if (c[0] == '%' && c[1] && c[2] && sscanf(c + 1, "%2x", &h) == 1) { dec[o++] = (char)h; c += 2; }
            else dec[o++] = *c;
        }
        dec[o] = '\0';
        base = dec;
    }
    set_custom_labels(base, net ? "Network \xC2\xB7 video" : "Files \xC2\xB7 video");
    start_video_path(path, 1);
}

/* A video item of the daemon's queue became current (media_mixed.c). */
void media_video_start_queued(const char *path, const char *title, const char *folder) {
    const char *sl = strrchr(path, '/'), *dot = strrchr(path, '.');
    char meta[128];
    snprintf(meta, sizeof(meta), "%.80s \xC2\xB7 %.16s", folder && folder[0] ? folder : "Files", (dot && dot[1]) ? dot + 1 : "Video"); media_meta_caps(meta);
    set_custom_labels(title && title[0] ? title : (sl ? sl + 1 : path), meta);
    if (title && title[0]) snprintf(g_custom_vid_title, sizeof(g_custom_vid_title), "%.127s", title);   /* keep its dots */
    g_vq_on = 0; g_mq_on = 1;
    start_video_path(path, 1);
}

void media_video_park_queued(const char *path, const char *title, const char *folder) {
    const char *dot = strrchr(path, '.');
    char meta[128];
    snprintf(meta, sizeof(meta), "%.80s \xC2\xB7 %.16s", folder && folder[0] ? folder : "Files", (dot && dot[1]) ? dot + 1 : "Video"); media_meta_caps(meta);
    set_custom_labels(title, meta);
    snprintf(g_custom_vid_title, sizeof(g_custom_vid_title), "%.127s", title);
    snprintf(g_cur_path, sizeof(g_cur_path), "%s", path);
    g_vq_on = 0; g_mq_on = 1; g_cur_custom = 1; g_use_custom_vid = 1;
    g_stopped = 1; g_stop_at = 0;
    media_session_set_tab(MEDIA_TAB_VIDEO);
}

/* The daemon's current item is no longer a video (a song, a stop, another
 * client): the queued video goes, the player follows the music. */
void media_video_queue_left(void) {
    if (!g_mq_on) return;
    media_player_prefs_t *p = media_prefs_rw();
    g_mq_on = 0; g_fails = 0;   /* a song plays */
    if (video_player_active() || p->video_playing) { video_player_stop(); p->video_playing = 0; }
    if (g_stopped) { g_stopped = 0; g_cur_path[0] = '\0'; }
    if (media_session_tab() == MEDIA_TAB_VIDEO) media_session_set_tab(MEDIA_TAB_MUSIC);
}

static const char *vq_ext(int i) { const char *d = strrchr(g_vq_names[i], '.'); return (d && d[1]) ? d + 1 : "Video"; }
static void vq_start(int i) {
    g_mq_on = 0;
    g_vq_idx = clampi(i, 0, g_vq_count - 1);
    char full[1300], meta[128];
    snprintf(full, sizeof(full), "%.1023s/%.255s", g_vq_dir, g_vq_names[g_vq_idx]);
    const char *sl = strrchr(g_vq_dir, '/');
    snprintf(meta, sizeof(meta), "%.80s \xC2\xB7 %.16s", (sl && sl[1]) ? sl + 1 : g_vq_dir, vq_ext(g_vq_idx)); media_meta_caps(meta);
    set_custom_labels(g_vq_names[g_vq_idx], meta);
    start_video_path(full, 1);
}
/* Opened from Files: the playlist is the videos directly in that folder, in the
 * Files sort order with its hidden-entry rule; one readdir, no recursion. */
void media_video_play_in_folder(const char *path) {
    if (!path || !path[0]) return;
    if (media_mq_open_dir(path) == 0) return;   /* the folder's songs and videos (media_mixed.c) */
    const char *slash = strrchr(path, '/');
    size_t dl = slash ? (size_t)(slash - path) : 0;
    if (!slash || dl == 0 || dl >= sizeof(g_vq_dir)) { media_video_play_file(path); return; }
    if (g_vq_on && strlen(g_vq_dir) == dl && strncmp(g_vq_dir, path, dl) == 0 && is_loaded(path)) {
        media_session_set_tab(MEDIA_TAB_VIDEO);   /* same folder list, same video: keep playing */
        return;
    }
    memcpy(g_vq_dir, path, dl); g_vq_dir[dl] = '\0';
    const sys_prefs_t *pr = prefs_get();
    int at = -1;
    int n = folder_scan(g_vq_dir, slash + 1, pr->sort_order, pr->show_hidden, media_lib_is_video,
                        g_vq_names, MEDIA_MAX_VIDEOS, &at);
    if (n <= 0 || at < 0) { media_video_play_file(path); return; }
    g_vq_on = 1; g_vq_count = n;
    vq_start(at);
}

int media_vq_count(void) { return g_mq_on ? media_session_status()->count : g_vq_on ? g_vq_count : media_video_count(); }
int media_vq_index(void) { return g_mq_on ? media_session_status()->index : g_vq_on ? g_vq_idx : media_prefs_get()->video_idx; }
static const music_track_t *mq_item(int idx) {
    int n = 0;
    const music_track_t *q = media_session_queue(&n);
    return (q && idx >= 0 && idx < n) ? &q[idx] : NULL;
}
int media_vq_lib(int idx) { return g_mq_on || g_vq_on ? -1 : idx; }
const char *media_vq_title(int idx) {
    if (g_mq_on) { const music_track_t *t = mq_item(idx); return t ? t->title : ""; }
    if (!g_vq_on) return media_video_title(idx);
    static char t[FOLDER_NAME_MAX];
    snprintf(t, sizeof(t), "%.255s", g_vq_names[clampi(idx, 0, g_vq_count - 1)]);
    char *dot = strrchr(t, '.'); if (dot && dot != t) *dot = '\0';
    return t;
}
const char *media_vq_meta(int idx) {
    if (g_mq_on) { const music_track_t *t = mq_item(idx); return !t ? "" : t->video ? "Video" : t->artist[0] ? t->artist : "Music"; }
    if (!g_vq_on) return media_video_meta(idx);
    static char m[32];
    snprintf(m, sizeof(m), "%.16s", vq_ext(clampi(idx, 0, g_vq_count - 1)));
    return m;
}
void media_vq_select(int idx) {
    if (g_mq_on) { char c[32]; snprintf(c, sizeof(c), "SELECT %d", idx); media_session_cmd(c); return; }
    if (g_vq_on) vq_start(idx); else media_video_select(idx);
}

/* Called by media_stop_active() before it resets the position. */
void media_video_mark_stopped(int pos) {
    if (!g_cur_path[0]) return;
    int dur = g_live_vid_dur;
    /* What Play will do: mpv's watch-later resume, which (like save_position) is
     * dropped near the start and the end; the "video resume: restart" setting wins. */
    g_stop_at = (prefs_get()->video_resume || pos < 5 || (dur > 0 && pos > dur - 10)) ? 0 : pos;
    g_stopped = 1;
}
int media_video_stopped(void)  { return g_stopped; }
void media_video_forget_stopped(void) { if (g_stopped && !g_mq_on) { g_stopped = 0; g_cur_path[0] = '\0'; } }
void media_video_clear(void) {
    g_stopped = 0; g_stop_at = 0; g_mq_on = 0; g_vq_on = 0; g_vq_count = 0;
    g_cur_path[0] = '\0'; g_custom_vid_title[0] = '\0'; g_custom_vid_meta[0] = '\0';
}
const char *media_video_cur_path(void) { return g_cur_path; }
int media_video_start_at(void) { return g_stopped ? g_stop_at : 0; }
/* Play from the stopped state: 1 started, 0 = the file is gone (stopped state cleared). */
int media_video_resume(void) {
    if (!g_stopped) return 1;
    if (g_mq_on) { g_stopped = 0; media_session_cmd("PLAY"); return 1; }   /* the daemon: a gone file is skipped */
    if (access(g_cur_path, R_OK) != 0) { g_stopped = 0; g_cur_path[0] = '\0'; return 0; }
    start_video_path(g_cur_path, g_cur_custom);
    return 1;
}

void media_video_toggle(void) {
    media_player_prefs_t *p = media_prefs_rw();
    g_left_paused = 0;   /* the user's own play / pause wins */
    if (g_stopped) { media_video_resume(); return; }
    if (!video_player_active()) {
        if (g_mq_on) media_session_cmd("PLAY");   /* the daemon asks for the video again (vseq) */
        else if (g_vq_on) vq_start(g_vq_idx);
        else if (media_video_count() > 0) media_video_select(p->video_idx);
        return;
    }
    p->video_playing = !p->video_playing;
    if (p->video_playing) end_music();
    video_player_toggle_pause();
}
void media_video_pause_on_leave(void) {
    if (g_stopped || !video_player_active() || !media_prefs_get()->video_playing) return;
    media_video_toggle();
    g_left_paused = 1;
}
void media_video_resume_on_return(void) {
    if (!g_left_paused) return;
    g_left_paused = 0;
    if (!g_stopped && video_player_active() && !media_prefs_get()->video_playing) media_video_toggle();
}
void media_video_step(int delta) {   /* wraps only with repeat all */
    if (g_mq_on) { media_session_cmd(delta > 0 ? "NEXT" : "PREV"); return; }   /* the next item may be a song */
    int c = media_vq_count(), n = media_vq_index() + delta;
    if (c <= 0) return;
    if (media_prefs_get()->repeat != REPEAT_ALL && (n < 0 || n >= c)) n = n < 0 ? 0 : c - 1;
    media_vq_select((n + c) % c);
}
/* Tracks are only ever the file's real ones (video_tracks.c); with nothing loaded
 * there is nothing to show or cycle (the old demo names are gone). */
void media_sub_cycle(void) { if (video_player_active()) video_player_cycle_sub(); }
const char *media_sub_label(void) { return video_player_active() ? video_player_sub_label() : "Not loaded"; }
void media_audio_cycle(void) { if (video_player_active()) video_player_cycle_audio(); }
const char *media_audio_label(void) { return video_player_active() ? video_player_audio_label() : "Not loaded"; }
void media_pic_cycle(void) {
    media_player_prefs_t *p = media_prefs_rw();
    p->pic_mode = (media_picture_t)((p->pic_mode + 1) % PIC_COUNT); video_player_set_picture((int)p->pic_mode);
}
const char *media_pic_label(void) { static const char *l[PIC_COUNT] = {"Fit", "Fill", "Stretch"}; return l[clampi(media_prefs_get()->pic_mode, 0, PIC_COUNT - 1)]; }
