/* SPDX-License-Identifier: AGPL-3.0-only */
/* Stream facts for the info sheet (docs/ux/01-media-apps.md §3.2.3), asked
 * for once when the sheet opens. mpv_get_property_async: a synchronous read
 * waits for mpv's core lock (5-20 ms a call while a video plays, video_props.c),
 * so the ~16 reads are queued at once and their replies arrive with the events
 * drained on the UI thread; the sheet fills in as they land. A failed read
 * (no file, property unknown to this mpv) leaves that value empty. */
#include "domains/media/video_player.h"
#include "domains/media/video_player_priv.h"

#include <stdio.h>
#include <string.h>

#define VI_REPLY_BASE 0x56490000u   /* reply_userdata: base + key */

static const char *const k_props[VI_COUNT] = {
    [VI_TITLE] = "media-title",
    [VI_FILENAME] = "filename",
    [VI_PATH] = "path",
    [VI_FORMAT] = "file-format",
    [VI_DUR] = "duration",
    [VI_SIZE] = "file-size",
    [VI_W] = "current-tracks/video/demux-w",
    [VI_H] = "current-tracks/video/demux-h",
    [VI_FPS] = "current-tracks/video/demux-fps",
    [VI_VCODEC] = "current-tracks/video/codec",
    [VI_PROFILE] = "current-tracks/video/codec-profile",
    [VI_PIXFMT] = "video-params/pixelformat",
    [VI_DECODER] = "current-tracks/video/decoder-desc",
    [VI_VBITRATE] = "video-bitrate",
    [VI_ACODEC] = "current-tracks/audio/codec",
    [VI_ACH] = "current-tracks/audio/demux-channel-count",
    [VI_ARATE] = "current-tracks/audio/demux-samplerate",
    [VI_ABITRATE] = "audio-bitrate",
};

static char     g_val[VI_COUNT][160];
static unsigned g_gen;

void video_player_info_request(void) {
    memset(g_val, 0, sizeof(g_val));
    g_gen++;
    mpv_handle *m = vp_mpv();
    if (!m || !vp_active()) return;
    for (int k = 0; k < VI_COUNT; ++k)
        mpv_get_property_async(m, VI_REPLY_BASE + (unsigned)k, k_props[k], MPV_FORMAT_STRING);
}

void vp_info_event(const mpv_event *ev) {
    if (ev->event_id != MPV_EVENT_GET_PROPERTY_REPLY) return;
    if (ev->reply_userdata < VI_REPLY_BASE || ev->reply_userdata >= VI_REPLY_BASE + VI_COUNT) return;
    int k = (int)(ev->reply_userdata - VI_REPLY_BASE);
    const mpv_event_property *p = (const mpv_event_property *)ev->data;
    if (ev->error < 0 || !p || p->format != MPV_FORMAT_STRING || !p->data) return;
    const char *s = *(const char *const *)p->data;
    snprintf(g_val[k], sizeof(g_val[k]), "%s", s ? s : "");
    g_gen++;
}

const char *video_player_info(int key) { return key >= 0 && key < VI_COUNT ? g_val[key] : ""; }
unsigned    video_player_info_gen(void) { return g_gen; }
