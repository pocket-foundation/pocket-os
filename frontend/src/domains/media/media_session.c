/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/prefs.h"
#include "core/recents.h"
#include "core/sys_hw.h"
#include "domains/media/media_dots.h"
#include "domains/media/media_screen.h"
#include "domains/media/media_session.h"
#include "domains/media/media_browse_priv.h"
#include "domains/media/media_session_priv.h"
#include "domains/media/video_player.h"
#include "domains/media/video_player_priv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static music_status_t g_status;
static music_track_t *g_tracks;   /* the library (LIBLIST), malloc'd, g_count entries */
static int            g_count = 0;
static music_track_t *g_queue;    /* folder / list queue (LIST while status.queue) */
static int            g_qcount = 0, g_gen = -1, g_connected = 0;
static media_tab_t    g_tab          = MEDIA_TAB_MUSIC;
static time_t         g_sleep_deadline = 0;
static int            g_client_warned = 0, g_empty_warned = 0;
static audio_mixer_t  g_mixer = {.master_vol = 80, .music_vol = 100, .game_vol = 100, .max_vol = 150};
static media_display_mode_t g_disp = DISP_ART_VIZ;
static media_viz_style_t    g_viz = VIZ_PEAKS;

static media_player_prefs_t g_prefs = {
    .sleep_timer = SLEEP_OFF, .shuffle = 0, .repeat = REPEAT_OFF, .vspeed_idx = 1,
    .video_idx = 0, .video_playing = 0, .video_pos_sec = 0,
    .sub_idx = 1, .audio_idx = 0, .pic_mode = PIC_FIT,
};

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* UI mock data is opt-in (POCKET_DEMO=1) for screenshots and desktop previews.
 * Shipping firmware must never invent tracks, videos, or reading progress. */
static int demo_mode(void) { const char *e = getenv("POCKET_DEMO"); return e && e[0] && strcmp(e, "0") != 0; }
int media_demo(void) { return demo_mode(); }
music_track_t *media_lib_rw(int *n) { *n = g_count; return g_tracks; }
music_track_t *media_queue_rw(int *n) { *n = (g_status.queue && g_qcount > 0) ? g_qcount : 0; return g_queue; }

static void init_demo_fallback(void) {
    if (!demo_mode() || g_count > 0) return;
    const music_track_t demo[] = {
        {"Midnight City Drive", "Lo-Fi Synthwave", "Night Drive EP",    "Synthwave", 245, 0, 1, "", 0, 0, 0},
        {"Corridors of Time",   "Chrono Lo-Fi",    "Handheld Sessions", "LoFi",      222, 0, 1, "", 0, 0, 0},
        {"Rainy Shibuya",       "Banana Beats",    "Night Drive EP",    "Synthwave", 198, 0, 2, "", 0, 0, 0},
        {"Warm Tape Glow",      "Handheld Club",   "Handheld Sessions", "LoFi",      261, 0, 2, "", 0, 0, 0},
    };
    music_track_t *t = malloc(sizeof(demo));
    if (!t) return;
    memcpy(t, demo, sizeof(demo));
    free(g_tracks);
    g_tracks = t;
    g_count = 4;
    g_status.playing = 1; g_status.index = 0; g_status.count = g_count;
    g_status.pos_sec = 102; g_status.dur_sec = demo[0].dur_sec; g_status.volume = g_mixer.music_vol;
    snprintf(g_status.title, sizeof(g_status.title), "%s", demo[0].title); snprintf(g_status.artist, sizeof(g_status.artist), "%s", demo[0].artist);
}

void media_session_sync(void) {
    media_screen_leave_check();   /* Home / another app took the screen: pause the video */
    media_video_poll();
    if (g_sleep_deadline > 0 && time(NULL) >= g_sleep_deadline) {
        media_session_cmd("PAUSE");
        if (g_prefs.video_playing) media_video_toggle();
        g_prefs.sleep_timer = SLEEP_OFF;
        g_sleep_deadline = 0;
    }
    music_status_t st;
    if (music_client_status(&st) == 0) {
        g_client_warned = 0; g_status = st;
        if (!g_connected) { g_connected = 1; media_eq_pull(); }
        int want = (media_sw_master() * g_mixer.music_vol) / 100;   /* daemon (re)started with its own level */
        if (st.volume != want) {
            char vc[24]; snprintf(vc, sizeof(vc), "VOL %d", want);
            if (music_client_cmd(vc, NULL, 0) == 0) g_status.volume = want;
        }
        if (st.gen != g_gen || g_count == 0 || (!st.queue && g_count != st.count)) {   /* a list changed */
            music_track_t *lib = NULL, *q = NULL;
            int n = music_client_list_alloc("LIBLIST", &lib);
            if (n >= 0) { free(g_tracks); g_tracks = lib; g_count = n; }
            n = st.queue ? music_client_list_alloc("LIST", &q) : 0;
            free(g_queue); g_queue = q; g_qcount = n > 0 ? n : 0;
            g_gen = st.gen;
            media_lists_refresh();
        }
        media_remote_sync(&g_status);
        media_mq_sync(&g_status);   /* a video item of a mixed queue starts / ends here (media_mixed.c) */
        if (st.count == 0 && !g_empty_warned) {
            fprintf(stderr, "[PocketOS] music daemon has 0 tracks (POCKET_MUSIC_DIR=%s)\n", getenv("POCKET_MUSIC_DIR") ? getenv("POCKET_MUSIC_DIR") : "(unset)");
            g_empty_warned = 1;
        } else if (st.count > 0) g_empty_warned = 0;
    } else {
        if (!g_client_warned) { fprintf(stderr, "[PocketOS] music daemon unreachable at %s\n", music_sock_path()); g_client_warned = 1; }
        g_connected = 0;
        init_demo_fallback();
    }
}

void media_session_cmd(const char *cmd) {
    int starts = (strcmp(cmd, "PLAY") == 0 || strcmp(cmd, "TOGGLE") == 0 || strcmp(cmd, "NEXT") == 0 ||
                  strcmp(cmd, "PREV") == 0 || strncmp(cmd, "SELECT ", 7) == 0 || strncmp(cmd, "PLAYFILE ", 9) == 0 ||
                  strncmp(cmd, "LIBSELECT ", 10) == 0 || strncmp(cmd, "QUEUE ", 6) == 0);
    if ((starts || strcmp(cmd, "STOP") == 0) && (video_player_active() || g_prefs.video_playing)) {
        video_player_stop(); g_prefs.video_playing = 0;
    }
    if (starts) media_video_forget_stopped();   /* the song is the current item now */
    char resp[64] = "";
    if (music_client_cmd(cmd, resp, sizeof(resp)) == 0) {
        /* Released (bluetooth: a video or game had the stream) with nothing holding
         * it now, e.g. after a UI restart: take it back and play, never a no-op. */
        if (starts && strncmp(resp, "ERR released", 12) == 0 && media_mq_reacquire()) music_client_cmd(cmd, resp, sizeof(resp));
        media_session_sync();
        if (starts && g_status.playing && g_status.title[0] && !g_status.kind) {   /* recent activity keeps the file: A plays it */
            char path[1100] = "";
            if (strncmp(cmd, "PLAYFILE ", 9) == 0) snprintf(path, sizeof(path), "%s", cmd + 9);
            /* 'c': the daemon's current item; a PLAYFILE song resumed is not queue row g_status.index */
            else if (music_client_path(g_status.gen, 'c', 0, path, sizeof(path)) != 0) path[0] = '\0';
            g_tab = MEDIA_TAB_MUSIC;
            recents_add(REC_MUSIC, g_status.title, g_status.artist, path);
        }
        return;
    }
    if (!demo_mode()) { if (starts) media_mq_toast("The music service isn't running"); return; }
    init_demo_fallback();
    if (strcmp(cmd, "TOGGLE") == 0) g_status.playing = !g_status.playing;
    else if (strcmp(cmd, "PAUSE") == 0) g_status.playing = 0;
    else if (strcmp(cmd, "PLAY") == 0) g_status.playing = 1;
    else if (strcmp(cmd, "STOP") == 0) { g_status.playing = 0; g_status.pos_sec = 0; g_status.title[0] = g_status.artist[0] = '\0'; return; }
    else if (strcmp(cmd, "NEXT") == 0 && g_count > 0) {
        g_status.index = g_prefs.shuffle ? ((g_status.index + 2) % g_count) : ((g_status.index + 1) % g_count); g_status.pos_sec = 0; g_status.playing = 1;
    } else if (strcmp(cmd, "PREV") == 0 && g_count > 0) {
        g_status.index = (g_status.index - 1 + g_count) % g_count; g_status.pos_sec = 0; g_status.playing = 1;
    } else if ((strncmp(cmd, "SELECT ", 7) == 0 || strncmp(cmd, "LIBSELECT ", 10) == 0) && g_count > 0) {
        int s = atoi(strchr(cmd, ' ') + 1);
        if (s >= 0 && s < g_count) { g_status.index = s; g_status.pos_sec = 0; g_status.playing = 1; }
    } else if (strncmp(cmd, "QUEUE ", 6) == 0 && g_count > 0) {   /* demo: no list queue, play the pick */
        const char *p = strchr(cmd + 6, ' ');
        for (int k = atoi(cmd + 6); p && k > 0; --k) p = strchr(p + 1, ',');
        int s = p ? atoi(p + 1) : -1;
        if (s >= 0 && s < g_count) { g_status.index = s; g_status.pos_sec = 0; g_status.playing = 1; }
    } else if (strncmp(cmd, "VOL ", 4) == 0) { g_status.volume = clampi(atoi(cmd + 4), 0, g_mixer.max_vol);
    } else if (strncmp(cmd, "SEEK ", 5) == 0) {
        int d = g_status.dur_sec > 0 ? g_status.dur_sec : 200;
        g_status.pos_sec = clampi(g_status.pos_sec + atoi(cmd + 5), 0, d);
    } else if (strncmp(cmd, "PLAYFILE ", 9) == 0) {
        const char *p = cmd + 9, *sl = strrchr(p, '/');
        snprintf(g_status.title, sizeof(g_status.title), "%.127s", sl ? sl + 1 : p);
        snprintf(g_status.artist, sizeof(g_status.artist), "Local File");
        g_status.pos_sec = 0; g_status.playing = 1;
        return;
    }
    if (g_count > 0) {
        snprintf(g_status.title, sizeof(g_status.title), "%s", g_tracks[g_status.index].title);
        snprintf(g_status.artist, sizeof(g_status.artist), "%s", g_tracks[g_status.index].artist); g_status.dur_sec = g_tracks[g_status.index].dur_sec;
    }
}

const music_status_t *media_session_status(void) { return &g_status; }

const music_track_t *media_session_tracks(int *out_count) {
    if (out_count) *out_count = g_count;
    return g_tracks;
}
const music_track_t *media_session_queue(int *out_count) {
    int folder = g_status.queue && g_qcount > 0;
    if (out_count) *out_count = folder ? g_qcount : g_count;
    return folder ? g_queue : g_tracks;
}
int media_session_lib_index(void) {
    if (!g_status.queue) return g_status.index;
    return g_status.queue == 2 ? media_list_lib_index(g_status.index, g_status.count) : -1;
}
int media_session_lib_more(void) { return g_status.more; }

void media_session_seek(int delta_sec) {
    if (g_tab == MEDIA_TAB_VIDEO) {
        int dur = media_video_dur(-1);
        g_prefs.video_pos_sec = clampi(g_prefs.video_pos_sec + delta_sec, 0, dur);
        video_player_seek(delta_sec);
        return;
    }
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "SEEK %d", delta_sec);
    media_session_cmd(cmd);
}

static int g_browse_mode = 0, g_from_browse = 0;
void media_session_set_tab(media_tab_t tab)      { g_tab = tab; }
media_tab_t media_session_tab(void)              { return g_tab; }
void media_session_set_browse(int browse)        { g_browse_mode = browse ? 1 : 0; }
int  media_session_browse(void)                  { return g_browse_mode; }
void media_session_set_from_browse(int v)        { g_from_browse = v ? 1 : 0; }
int  media_session_from_browse(void)             { return g_from_browse; }
int  media_session_video_active(void)            { return video_player_active(); }
int  media_session_connected(void)               { return g_connected; }
int  media_session_now_stopped(void) { return media_session_cur_video() && media_video_stopped(); }
int  media_session_cur_video(void) { return video_player_active() || g_prefs.video_playing || (g_status.kind && g_status.title[0]); }
/* The UI loop while a video is loaded: new frames wake it (an SDL event from
 * mpv's update callback), so it only needs a full-rate loop when that is not
 * available (the idle timeout itself: media_screen_wait_ms). */
int  media_session_video_busy(void)             { return video_player_active() && !video_player_event_driven(); }
const char *media_session_now_title(void)        { return (video_player_active() || g_prefs.video_playing) ? media_video_title(-1) : g_status.title; }
int  media_session_now_playing(void)             { return (video_player_active() || g_prefs.video_playing) ? g_prefs.video_playing : (g_status.playing && g_status.title[0]); }
int media_session_has_track(void) { return g_status.count > 0 && g_status.title[0] != '\0'; }
int media_session_has_video(void) { return media_video_count() > 0; }
/* Hardware play / pause: a loaded or stopped video is the current item (a stopped one starts again). */
void media_session_toggle_active(void) { if (media_session_video_active() || media_video_stopped()) media_video_toggle(); else media_session_cmd("TOGGLE"); }
void media_stop_active(void) {
    if (video_player_active() || g_prefs.video_playing || media_video_stopped() || (g_status.kind && g_status.title[0])) {
        g_prefs.video_playing = 0; g_prefs.video_pos_sec = 0;
        video_player_stop();
        media_video_clear();
    }
    media_session_cmd("STOP");   /* nothing stays loaded (§2.2.2) */
}
void media_session_shutdown(void) { video_player_stop(); vt_shutdown(); media_vthumb_shutdown(); media_art_shutdown(); md_bake_shutdown(); md_viz_shutdown(); }
void media_music_play_file(const char *path) {
    if (!path || !path[0]) return;
    g_tab = MEDIA_TAB_MUSIC;
    if (video_player_active() && g_prefs.video_playing) { g_prefs.video_playing = 0; video_player_toggle_pause(); }
    char cmd[512]; snprintf(cmd, sizeof(cmd), "PLAYFILE %.490s", path); media_session_cmd(cmd);
}
/* Opened from Files: that folder's audio and video files are the queue
 * (media_mixed.c); PLAYFILE if pocket-musicd can't. */
void media_music_play_in_folder(const char *path) {
    if (media_mq_open_dir(path) != 0) media_music_play_file(path);
}
const audio_mixer_t *media_mixer_get(void)       { return &g_mixer; }
/* Kept as an API for callers; the music channel is remembered now (user decision), so no reset. */
void media_mixer_music_follow(void) { }
const char *media_mixer_music_label(char *buf, int cap) {
    if (g_mixer.music_vol >= 100) snprintf(buf, (size_t)cap, "100%%");
    else if (g_mixer.music_vol <= 0) snprintf(buf, (size_t)cap, "Muted");
    else snprintf(buf, (size_t)cap, "%d%%", g_mixer.music_vol);
    return buf;
}

void media_mixer_set_max_vol(int max_vol) {
    g_mixer.max_vol = clampi(max_vol, 100, 150);
    g_mixer.master_vol = clampi(g_mixer.master_vol, 0, g_mixer.max_vol);
}

/* Handheld: the codec applies master <= 100 % (sys_hw), so software only adds boost; desktop: all software. */
int media_sw_master(void) { return (!sys_hw_is_handheld() || g_mixer.master_vol > 100) ? g_mixer.master_vol : 100; }
void media_mixer_adjust(int channel, int delta) {
    if (channel == 0) g_mixer.master_vol = clampi(g_mixer.master_vol + delta, 0, g_mixer.max_vol);
    else if (channel == 1) g_mixer.music_vol = clampi(g_mixer.music_vol + delta, 0, 100);
    else if (channel == 2) g_mixer.game_vol = clampi(g_mixer.game_vol + delta, 0, 100);
    int eff_music = (media_sw_master() * g_mixer.music_vol) / 100;
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "VOL %d", eff_music);
    if (!g_connected || g_status.volume != eff_music) media_session_cmd(cmd);   /* up to 100 % the codec does it all */
    video_player_set_vol(media_sw_master());
}

media_display_mode_t media_display_mode_get(void) { return g_disp; }
void media_display_mode_set(media_display_mode_t mode) { if (mode >= 0 && mode < DISP_COUNT) g_disp = mode; }
const char *media_display_mode_name(media_display_mode_t mode) {
    static const char *n[DISP_COUNT] = {"Art", "Art+Viz", "Viz", "None"};
    return (mode >= 0 && mode < DISP_COUNT) ? n[mode] : "Art";
}
media_viz_style_t media_viz_style_get(void) { return g_viz; }
void media_viz_style_set(media_viz_style_t style) { if (style >= 0 && style < VIZ_COUNT) g_viz = style; }
const char *media_viz_style_name(media_viz_style_t style) {
    static const char *n[VIZ_COUNT] = {
        "Peaks", "Horizon", "Grid", "Lanterns", "Sleepy Moon"};
    return ((int)style >= 0 && style < VIZ_COUNT) ? n[style] : "Peaks";
}
const media_player_prefs_t *media_prefs_get(void) { return &g_prefs; }
media_player_prefs_t *media_prefs_rw(void) { return &g_prefs; }

void media_sleep_set(media_sleep_t s) {
    static const int secs[SLEEP_COUNT] = {0, 900, 1800, 3600};
    g_prefs.sleep_timer = (s >= 0 && s < SLEEP_COUNT) ? s : SLEEP_OFF;
    int d = secs[g_prefs.sleep_timer];
    g_sleep_deadline = d ? (time(NULL) + d) : 0;
}
void media_sleep_cycle(void) { media_sleep_set((media_sleep_t)((g_prefs.sleep_timer + 1) % SLEEP_COUNT)); }
int  media_sleep_remaining_sec(void) {
    if (g_sleep_deadline <= 0) return 0;
    time_t rem = g_sleep_deadline - time(NULL);
    return rem > 0 ? (int)rem : 0;
}
const char *media_sleep_label(media_sleep_t s) {
    static const char *lbl[SLEEP_COUNT] = {"Off", "15m", "30m", "60m"};
    return (s >= 0 && s < SLEEP_COUNT) ? lbl[s] : "Off";
}

int media_liked_current(void) {
    int n = 0; const music_track_t *q = media_session_queue(&n);
    return (g_status.title[0] && g_status.index >= 0 && g_status.index < n) ? q[g_status.index].liked : 0;
}

void media_liked_toggle(void) { media_like_set(-1, !media_liked_current()); }
void media_shuffle_toggle(void) {
    g_prefs.shuffle = !g_prefs.shuffle;
    char cmd[24]; snprintf(cmd, sizeof(cmd), "SHUFFLE %d", g_prefs.shuffle); media_session_cmd(cmd);
}
void media_repeat_cycle(void) {
    g_prefs.repeat = (media_repeat_t)((g_prefs.repeat + 1) % REPEAT_COUNT); char cmd[24]; snprintf(cmd, sizeof(cmd), "REPEAT %d", (int)g_prefs.repeat); media_session_cmd(cmd); video_player_set_loop(g_prefs.repeat == REPEAT_ONE);
}
const char *media_repeat_label(media_repeat_t r) {
    static const char *lbl[REPEAT_COUNT] = {"Off", "All", "One"};
    return (r >= 0 && r < REPEAT_COUNT) ? lbl[r] : "Off";
}
/* Playback speed is video only (user decision 2026-12-13): music always plays at 1x. */
void media_speed_cycle(void) {
    static const double rates[5] = {0.5, 1.0, 1.5, 2.0, 2.5};
    g_prefs.vspeed_idx = (g_prefs.vspeed_idx + 1) % 5;
    video_player_set_speed(rates[g_prefs.vspeed_idx]);
}
int media_speed_cur(void) { return clampi(g_prefs.vspeed_idx, 0, 4); }

