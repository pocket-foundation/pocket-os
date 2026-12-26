/* SPDX-License-Identifier: AGPL-3.0-only */
/* Info sheet rows (docs/ux/01-media-apps.md §2.2.3 song, §3.2.3 video): a
 * read-only list of label / value pairs. Labels are chrome; values
 * keep their case (tags, file names, paths). Read once when the sheet opens:
 *  - song: pocket-musicd INFO (tags + stream headers of the current file);
 *  - video: async mpv reads (video_info.c) that land over the next frames, so
 *    the rows are rebuilt when a reply arrives (gen), never polled.
 * A field that is not known is left out rather than shown as "unknown". */
#include "domains/media/media_sheets.h"
#include "domains/media/media_session.h"
#include "domains/media/media_ui.h"
#include "domains/media/video_player.h"
#include "core/kb.h"
#include "music_client.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static media_info_row_t g_rows[MEDIA_INFO_MAX];
static int              g_n, g_video;
static unsigned         g_vgen;

static void add(const char *label, const char *val, int mid) {
    if (!val || !val[0] || g_n >= MEDIA_INFO_MAX) return;
    media_info_row_t *r = &g_rows[g_n++];
    snprintf(r->label, sizeof(r->label), "%s", label);
    snprintf(r->val, sizeof(r->val), "%s", val);
    r->mid = mid;
}

static void fmt_size(long long b, char *o, size_t cap) {
    if (b <= 0) { o[0] = '\0'; return; }
    if (b >= 1024LL * 1024 * 1024) snprintf(o, cap, "%.2f GB", (double)b / (1024.0 * 1024.0 * 1024.0));
    else if (b >= 1024 * 1024) snprintf(o, cap, "%.1f MB", (double)b / (1024.0 * 1024.0));
    else snprintf(o, cap, "%lld KB", (b + 1023) / 1024);
}

static void fmt_rate(int hz, char *o, size_t cap) {
    if (hz <= 0) { o[0] = '\0'; return; }
    if (hz % 1000 == 0) snprintf(o, cap, "%d kHz", hz / 1000);
    else snprintf(o, cap, "%.1f kHz", hz / 1000.0);
}

static void fmt_channels(int ch, char *o, size_t cap) {
    if (ch <= 0) o[0] = '\0';
    else if (ch == 1) snprintf(o, cap, "Mono");
    else if (ch == 2) snprintf(o, cap, "Stereo");
    else if (ch == 6) snprintf(o, cap, "5.1");
    else if (ch == 8) snprintf(o, cap, "7.1");
    else snprintf(o, cap, "%d channels", ch);
}

static void fmt_kbps(double bps, int avg, char *o, size_t cap) {
    if (bps <= 0) { o[0] = '\0'; return; }
    double k = bps / 1000.0;
    if (k >= 10000) snprintf(o, cap, "%.1f mbps%s", k / 1000.0, avg ? " average" : "");
    else snprintf(o, cap, "%.0f kbps%s", k, avg ? " average" : "");
}

/* mpv / tag codec names -> how people write them. */
static const char *codec_name(const char *c) {
    static const char *const map[][2] = {
        {"h264", "H.264"}, {"hevc", "H.265"}, {"mpeg4", "MPEG-4"}, {"mpeg2video", "MPEG-2"}, {"mpeg1video", "MPEG-1"},
        {"msmpeg4v3", "DivX 3"}, {"eac3", "E-AC-3"}, {"ac3", "AC-3"}, {"dts", "DTS"}, {"truehd", "TrueHD"},
        {"mp3", "MP3"}, {"mp3float", "MP3"}, {"flac", "FLAC"}, {"vorbis", "Ogg Vorbis"}, {"opus", "Opus"},
        {"pcm", "WAV (PCM)"}};
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i) if (strcmp(c, map[i][0]) == 0) return map[i][1];
    return c;
}

/* ---- song ---------------------------------------------------------------- */

static const char *kv(char *const *keys, char *const *vals, int n, const char *k) {
    for (int i = 0; i < n; ++i) if (strcmp(keys[i], k) == 0) return vals[i];
    return "";
}

static void rg_value(const char *gain, const char *peak, char *o, size_t cap) {
    o[0] = '\0';
    if (!gain[0]) return;
    int n = snprintf(o, cap, "%+.2f db", atoi(gain) / 100.0);
    if (peak[0] && n > 0 && (size_t)n < cap) snprintf(o + n, cap - (size_t)n, " \xC2\xB7 peak %.3f", atoi(peak) / 100000.0);
}

static void build_song(void) {
    char *r = music_client_cmd_alloc("INFO", NULL);
    if (!r || strncmp(r, "INFO", 4) != 0) {
        add("Status", "The music player is not reachable", 0);
        free(r);
        return;
    }
    char *keys[32], *vals[32];
    int n = 0;
    for (char *line = strchr(r, '\n'); line && n < 32;) {
        char *s = line + 1, *e = strchr(s, '\n'), *eq;
        if (e) *e = '\0';
        if ((eq = strchr(s, '=')) != NULL) { *eq = '\0'; keys[n] = s; vals[n++] = eq + 1; }
        line = e;
    }
#define K(k) kv(keys, vals, n, k)
    const music_status_t *ms = media_session_status();
    char b[160], b2[64];
    add("Title", K("title")[0] ? K("title") : ms->title, 0);
    add("Artist", K("artist"), 0);
    add("Album", K("album"), 0);
    add("Album artist", K("albumartist"), 0);
    if (K("track")[0]) {
        if (K("disc")[0]) snprintf(b, sizeof(b), "%s \xC2\xB7 disc %s", K("track"), K("disc"));
        else snprintf(b, sizeof(b), "%s", K("track"));
        add("Track", b, 0);
    }
    add("Year", K("year"), 0);
    add("Genre", K("genre"), 0);
    int dur = atoi(K("dur"));
    if (dur <= 0) dur = ms->dur_sec;
    if (dur > 0) { media_fmt_time(dur, b, sizeof(b)); add("Duration", b, 0); }
    if (K("codec")[0]) add("Format", codec_name(K("codec")), 0);
    fmt_rate(atoi(K("rate")), b, sizeof(b)); add("Sample rate", b, 0);
    if (K("bits")[0]) { snprintf(b, sizeof(b), "%s-bit", K("bits")); add("Bit depth", b, 0); }
    fmt_channels(atoi(K("ch")), b, sizeof(b)); add("Channels", b, 0);
    fmt_kbps(atof(K("kbps")) * 1000.0, K("kbps_avg")[0] == '1', b, sizeof(b)); add("Bitrate", b, 0);
    rg_value(K("rg_track"), K("rg_tpeak"), b, sizeof(b)); add("ReplayGain track", b, 0);
    rg_value(K("rg_album"), K("rg_apeak"), b, sizeof(b)); add("ReplayGain album", b, 0);
    fmt_size(atoll(K("size")), b2, sizeof(b2)); add("File size", b2, 0);
    add("Path", K("path"), 1);
#undef K
    free(r);
}

/* ---- video --------------------------------------------------------------- */

static const char *V(int k) { return video_player_info(k); }

static void sel_track(int type, char *o, size_t cap) {
    video_track_t t[VIDEO_TRACK_MAX];
    int n = video_player_tracks(type, t, VIDEO_TRACK_MAX);
    snprintf(o, cap, "%s", n == 0 ? "None" : "Off");
    for (int i = 0; i < n; ++i) if (t[i].selected) { snprintf(o, cap, "%s", t[i].label); break; }
    if (n > 1) { size_t l = strlen(o); snprintf(o + l, cap - l, " (%d tracks)", n); }
}

static void container_name(char *o, size_t cap) {
    const char *f = V(VI_FORMAT), *p = V(VI_PATH)[0] ? V(VI_PATH) : media_video_cur_path(), *dot = strrchr(p, '.');
    char ext[16] = "";
    if (dot && strlen(dot + 1) < sizeof(ext)) kb_upper(ext, sizeof(ext), dot + 1);
    if (!f[0]) { snprintf(o, cap, "%s", ext); return; }
    if (strstr(f, "matroska")) snprintf(o, cap, "%s", strcmp(ext, "WEBM") == 0 ? "WebM" : "Matroska (MKV)");
    else if (strstr(f, "mp4") && ext[0]) snprintf(o, cap, "%s", ext);
    else { snprintf(o, cap, "%s", f); char *c = strchr(o, ','); if (c) *c = '\0'; }
}

static void build_video(void) {
    char b[200], b2[64];
    const char *path = V(VI_PATH)[0] ? V(VI_PATH) : media_video_cur_path();
    const char *slash = strrchr(path, '/'), *file = slash ? slash + 1 : path;
    if (!video_player_active() || media_video_stopped()) {   /* stopped: what the file system knows */
        add("Title", media_video_title(-1), 0);
        add("File", file, 0);
        container_name(b, sizeof(b)); add("Container", b, 0);
        struct stat st;
        if (path[0] && stat(path, &st) == 0) { fmt_size((long long)st.st_size, b2, sizeof(b2)); add("File size", b2, 0); }
        add("Streams", "Shown while the video plays", 0);
        add("Path", path, 1);
        return;
    }
    add("Title", V(VI_TITLE)[0] ? V(VI_TITLE) : file, 0);
    if (strcmp(V(VI_TITLE), file) != 0) add("File", file, 0);
    container_name(b, sizeof(b)); add("Container", b, 0);
    double dur = atof(V(VI_DUR)), fps = atof(V(VI_FPS));
    long long size = atoll(V(VI_SIZE));
    if (dur > 0.5) { media_fmt_time((int)dur, b, sizeof(b)); add("Duration", b, 0); }
    if (atoi(V(VI_W)) > 0) { snprintf(b, sizeof(b), "%s \xC3\x97 %s", V(VI_W), V(VI_H)); add("Resolution", b, 0); }
    if (fps > 0.5) {
        if (fabs(fps - floor(fps + 0.5)) < 0.005) snprintf(b, sizeof(b), "%.0f fps", fps);
        else snprintf(b, sizeof(b), "%.3f fps", fps);
        add("Frame rate", b, 0);
    }
    if (V(VI_VCODEC)[0]) {
        char prof[48];
        kb_copy(prof, sizeof(prof), V(VI_PROFILE));
        snprintf(b, sizeof(b), "%s%s%s", codec_name(V(VI_VCODEC)), prof[0] ? " " : "", prof);
        add("Video codec", b, 0);
    }
    const char *pf = V(VI_PIXFMT);
    if (pf[0]) add("Bit depth", strstr(pf, "12") ? "12-bit" : (strstr(pf, "10") || strstr(pf, "p010")) ? "10-bit" : "8-bit", 0);
    const char *dec = V(VI_DECODER);
    if (dec[0]) add("Decoder", strstr(dec, "_cedar") ? "Hardware (cedar)" : "Software", 0);
    int avg = V(VI_VBITRATE)[0] == '\0';
    fmt_kbps(avg ? (dur > 0.5 && size > 0 ? (double)size * 8.0 / dur : 0) : atof(V(VI_VBITRATE)), avg, b, sizeof(b));
    add(avg ? "Bitrate" : "Video bitrate", b, 0);
    if (V(VI_ACODEC)[0]) add("Audio codec", codec_name(V(VI_ACODEC)), 0);
    fmt_channels(atoi(V(VI_ACH)), b, sizeof(b)); add("Audio channels", b, 0);
    fmt_rate(atoi(V(VI_ARATE)), b, sizeof(b)); add("Sample rate", b, 0);
    sel_track(VIDEO_TRACK_AUDIO, b, sizeof(b)); add("Audio track", b, 0);
    sel_track(VIDEO_TRACK_SUB, b, sizeof(b)); add("Subtitles", b, 0);
    fmt_size(size, b2, sizeof(b2)); add("File size", b2, 0);
    add("Path", path, 1);
}

/* ---- sheet --------------------------------------------------------------- */

void media_info_open(media_sheet_state_t *st) {
    st->kind = MEDIA_SHEET_INFO;
    st->from_options = 1;
    st->info_top = 0;
    g_n = 0;
    g_video = media_session_tab() == MEDIA_TAB_VIDEO;
    if (g_video) {
        video_player_info_request();
        g_vgen = video_player_info_gen();
        build_video();
    } else {
        build_song();
    }
}

int media_info_rows(const media_info_row_t **rows) {
    if (g_video && g_vgen != video_player_info_gen()) {   /* replies landed: rebuild (cheap, no mpv calls) */
        g_vgen = video_player_info_gen();
        g_n = 0;
        build_video();
    }
    *rows = g_rows;
    return g_n;
}

void media_info_scroll(media_sheet_state_t *st, int delta) {
    const media_info_row_t *rows;
    int n = media_info_rows(&rows), vis = media_info_visible();
    st->info_top += delta;
    if (st->info_top > n - vis) st->info_top = n - vis;
    if (st->info_top < 0) st->info_top = 0;
}
