/* SPDX-License-Identifier: AGPL-3.0-only */
/* Mixed queues (docs/ux/01-media-apps.md §4): a Files folder, a playlist or Up
 * Next may hold songs and videos. pocket-musicd owns the one queue (order,
 * shuffle, repeat, edits, gapless runs of songs). When its current item is a
 * video it stops its audio and bumps a counter (STATUS kind=1, vseq); this side
 * sees that on the normal status sync (no extra polling), plays the file in
 * libmpv and sends NEXT at its end. The song/video kind of the current item
 * picks the screen and the keys. */
#include "core/audio_out.h"
#include "core/prefs.h"
#include "core/recents.h"
#include "domains/media/media_session.h"
#include "domains/media/media_session_priv.h"
#include "domains/media/video_player.h"

#include <stdio.h>
#include <string.h>

static int  g_init, g_seen_vseq, g_seen_miss, g_hold, g_busy;
static const char *g_toast;
static char g_dir[1024];   /* the folder the last mixed queue came from */

void media_session_set_hold(int on) { g_hold = on ? 1 : 0; }
int  media_session_held(void) { return g_hold; }
void media_mq_toast(const char *msg) { g_toast = msg; }

int media_mq_reacquire(void) {
    if (g_hold || video_player_active()) return 0;   /* a game or a video really has the stream */
    if (audio_out_taken()) audio_out_give();
    else music_client_cmd("ACQUIRE", NULL, 0);
    return 1;
}

/* The item the daemon is on is a video the UI is not playing (UI restart): show
 * it stopped on Video Controls; A asks the daemon to play it. */
static void park_current(const music_status_t *st) {
    char path[1100];
    if (!st->kind || !st->title[0] || music_client_path(st->gen, 'q', st->index, path, sizeof(path)) != 0) return;
    int n = 0;
    const music_track_t *q = media_session_queue(&n);
    const music_track_t *t = (q && st->index >= 0 && st->index < n) ? &q[st->index] : NULL;
    media_video_park_queued(path, t ? t->title : st->title, t ? t->folder : NULL);
}

const char *media_session_take_toast(void) {
    const char *t = g_toast;
    g_toast = NULL;
    return t;
}

void media_mq_sync(const music_status_t *st) {
    if (g_busy) return;   /* the start below syncs again */
    if (!g_init) {   /* what the daemon did before this UI started is not a request */
        g_init = 1; g_seen_vseq = st->vseq; g_seen_miss = st->miss;
        park_current(st);
        return;
    }
    if (st->miss != g_seen_miss) { g_seen_miss = st->miss; g_toast = "File unavailable, skipped"; }
    if (!st->kind) {
        int pos = 0, dur = 0, run = media_prefs_rw()->video_playing, moved = st->out && media_video_queued() && video_player_active();
        if (moved) video_player_get_time(&pos, &dur);
        media_video_queue_left();
        if (moved) {   /* the browser took this video over: only this side knows where it was */
            char c[40];
            snprintf(c, sizeof(c), "SEEKMS %d", pos * 1000);
            music_client_cmd(c, NULL, 0);
            if (run) music_client_cmd("PLAY", NULL, 0);
        }
        return;
    }
    if (st->vseq == g_seen_vseq) return;
    g_seen_vseq = st->vseq;
    g_busy = 1;
    char path[1100];
    if (g_hold) media_session_cmd("NEXT");   /* a game is running: no video now, the music goes on */
    else if (music_client_path(st->gen, 'q', st->index, path, sizeof(path)) == 0) {
        int n = 0;
        const music_track_t *q = media_session_queue(&n);
        const music_track_t *t = (q && st->index >= 0 && st->index < n) ? &q[st->index] : NULL;
        media_video_start_queued(path, t ? t->title : NULL, t ? t->folder : NULL);
    }
    g_busy = 0;
}

/* Opened from Files (or a library folder): the audio and video files directly
 * in that folder, in the Files sort order with its hidden rule, are the queue,
 * starting at `path`. 0 = done; -1 = pocket-musicd can't (caller falls back). */
int media_mq_open_dir(const char *path) {
    const char *slash = path ? strrchr(path, '/') : NULL;
    if (!slash || slash == path || strlen(path) > 1000) return -1;
    size_t dl = (size_t)(slash - path);
    const music_status_t *st = media_session_status();
    if (media_video_queued() && media_video_loaded(path) && st->queue == 1 && strlen(g_dir) == dl &&
        strncmp(g_dir, path, dl) == 0) {
        media_session_set_tab(MEDIA_TAB_VIDEO);   /* the same video from the same folder: keep playing */
        return 0;
    }
    /* The same song from the same folder: just show the player (user request). 'c' is
     * the file really playing (a PLAYFILE song is not queue row st->index). */
    char cur[1100];
    if (st->queue == 1 && !st->kind && st->title[0] && strlen(g_dir) == dl && strncmp(g_dir, path, dl) == 0 &&
        music_client_path(st->gen, 'c', 0, cur, sizeof(cur)) == 0 && strcmp(cur, path) == 0) {
        media_session_set_tab(MEDIA_TAB_MUSIC);
        return 0;
    }
    media_player_prefs_t *pr = media_prefs_rw();
    /* stop first: with bluetooth the video holds the one stream and the daemon is released */
    if (video_player_active() || pr->video_playing) { video_player_stop(); pr->video_playing = 0; }
    const sys_prefs_t *p = prefs_get();
    char cmd[1100], resp[64] = "";
    snprintf(cmd, sizeof(cmd), "PLAYDIR %.*s\t%s\t%d\t%d\t1", (int)dl, path, slash + 1, p->sort_order, p->show_hidden);
    if (music_client_cmd(cmd, resp, sizeof(resp)) != 0 || strncmp(resp, "OK", 2) != 0) return -1;
    snprintf(g_dir, sizeof(g_dir), "%.*s", (int)dl, path);
    media_session_sync();   /* a video pick starts here (media_mq_sync) */
    if (!st->kind) {
        media_session_set_tab(MEDIA_TAB_MUSIC);
        if (st->playing && st->title[0]) recents_add(REC_MUSIC, st->title, st->artist, path);
    }
    return 0;
}
