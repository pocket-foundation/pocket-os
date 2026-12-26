/* SPDX-License-Identifier: AGPL-3.0-only */
/* mpv properties the UI reads every frame (position, duration,
 * idle state, scaled frame size), observed instead of read. A synchronous
 * mpv_get_property() waits for mpv's core lock: while a video plays that took
 * 5-20 ms a call on the A133P, several times a frame (the preview, the
 * fullscreen band, the stutter check). Observed values arrive with the events
 * drained on the UI thread and cost nothing to read. */
#include "domains/media/video_player.h"
#include "domains/media/video_player_priv.h"

#include <stdint.h>

enum { OBS_OUT_W = 0x5650, OBS_OUT_H, OBS_POS, OBS_DUR, OBS_IDLE, OBS_EOF };

static int    g_out_w, g_out_h, g_idle = 1, g_have_pos, g_eof_on, g_eof_new;
static double g_pos, g_dur;
/* The file the last loadfile asked for: until its START_FILE every end
 * (eof-reached, END_FILE) still queued belongs to the file it replaced, and
 * later only END_FILE of its playlist entry counts. A stale "could not play"
 * of the previous file must never skip a good one. */
static int     g_want_start, g_loaded_new;
static int64_t g_entry = -1;

void vp_props_file_start(void) { g_want_start = 1; g_eof_new = 0; g_loaded_new = 0; }
int  video_player_take_loaded(void) { int l = g_loaded_new; g_loaded_new = 0; return l; }

/* END_FILE of the current file: 1 = end, 2 = could not play; else 0. */
static int end_of(const mpv_event *ev) {
    const mpv_event_end_file *ef = (const mpv_event_end_file *)ev->data;
    if (!ef || g_want_start || ef->playlist_entry_id != g_entry) return 0;
    return ef->reason == MPV_END_FILE_REASON_EOF ? 1 : ef->reason == MPV_END_FILE_REASON_ERROR ? 2 : 0;
}

void vp_props_observe(mpv_handle *m) {
    mpv_observe_property(m, OBS_OUT_W, "video-out-params/dw", MPV_FORMAT_INT64);
    mpv_observe_property(m, OBS_OUT_H, "video-out-params/dh", MPV_FORMAT_INT64);
    mpv_observe_property(m, OBS_POS, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m, OBS_DUR, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m, OBS_IDLE, "core-idle", MPV_FORMAT_FLAG);
    /* keep-open=yes: at the end mpv holds the last frame and sends no END_FILE;
     * eof-reached turning on is the end of the file */
    mpv_observe_property(m, OBS_EOF, "eof-reached", MPV_FORMAT_FLAG);
}

void vp_props_event(const mpv_event *ev) {
    if (ev->event_id == MPV_EVENT_START_FILE && ev->data) {
        g_entry = ((const mpv_event_start_file *)ev->data)->playlist_entry_id;
        g_want_start = 0;
    } else if (ev->event_id == MPV_EVENT_FILE_LOADED && !g_want_start) g_loaded_new = 1;
    else if (ev->event_id == MPV_EVENT_END_FILE) { int e = end_of(ev); if (e > g_eof_new) g_eof_new = e; }
    if (ev->event_id != MPV_EVENT_PROPERTY_CHANGE) return;
    const mpv_event_property *p = (const mpv_event_property *)ev->data;
    if (!p) return;
    int have = p->data != NULL && p->format != MPV_FORMAT_NONE;   /* NONE: unavailable (no file) */
    int64_t i = have && p->format == MPV_FORMAT_INT64 ? *(const int64_t *)p->data : 0;
    double d = have && p->format == MPV_FORMAT_DOUBLE ? *(const double *)p->data : 0.0;
    switch (ev->reply_userdata) {
    case OBS_OUT_W: g_out_w = (int)i; break;
    case OBS_OUT_H: g_out_h = (int)i; break;
    case OBS_POS:   g_have_pos = have && d >= 0.0; g_pos = d; break;
    case OBS_DUR:   g_dur = d; break;
    case OBS_IDLE:  g_idle = have && p->format == MPV_FORMAT_FLAG ? *(const int *)p->data : 1; break;
    case OBS_EOF: {
        int on = have && p->format == MPV_FORMAT_FLAG ? *(const int *)p->data : 0;
        if (on && !g_eof_on && !g_want_start && !g_eof_new) g_eof_new = 1;
        g_eof_on = on;
        break;
    }
    default: break;
    }
}

void vp_props_out_size(int *w, int *h) { *w = g_out_w; *h = g_out_h; }
int  vp_props_core_idle(void) { return g_idle; }
int  vp_props_take_eof(void) { int e = g_eof_new; g_eof_new = 0; return e; }

int vp_props_time(int *pos_sec, int *dur_sec) {
    if (pos_sec && g_have_pos) *pos_sec = (int)g_pos;
    if (dur_sec && g_dur > 0.5) *dur_sec = (int)g_dur;
    return g_have_pos;
}

