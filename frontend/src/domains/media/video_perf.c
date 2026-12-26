/* SPDX-License-Identifier: AGPL-3.0-only */
/* A133P video profile for the in-process libmpv software renderer, measured
 * on the Brick Pro (docs/brick-pro-hardware.md, "Video decode"):
 *  - H.264 and HEVC decode on the video engine: FFmpeg's h264_cedar and
 *    hevc_cedar (libcedarc, os/package/pocketos-cedarc) are first in the
 *    decoder list; anything they refuse (10-bit / Main10, 4:2:2, libs
 *    missing) opens software h264 / hevc. hwdec stays
 *    off (no V4L2 / VAAPI here). 1080p30 in the UI: ~155 % of one core, full
 *    quality, vs ~255 % for software with deblocking skipped;
 *  - the decoder runs on mpv's own thread (vd-queue): a VE call blocks ~9 ms;
 *  - the expensive part is not decoding but the scale + RGB conversion that
 *    mpv_render_context_render() does on the UI thread (bicubic sws: ~88 ms a
 *    frame at 1024x768). Scaling to the exact render box in mpv's own filter
 *    thread (fast bilinear, 2 slice threads) leaves the UI thread an unscaled
 *    NEON yuv->bgra copy of ~7 ms;
 *  - software 1080p H.264 and 720p+ HEVC skip the in-loop deblocking filter
 *    (HEVC 1080p30: 9 -> 30 fps); the decoder is re-opened once at load;
 *  - stutter is judged from what actually happens: dropped frames over 10 s,
 *    from 2 s after a (re)start (the governor clocks up slowly when the VE
 *    decodes); only formats far beyond the CPU (HEVC 10-bit above 720p,
 *    >30 fps above 720p in software: 7-12 fps measured) warn at once. */
#define _POSIX_C_SOURCE 200809L
#include "domains/media/video_player.h"
#include "domains/media/video_player_priv.h"
#include "core/prof.h"

#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define STUTTER_WINDOW_MS 10000
#define STUTTER_DROP_PCT  10      /* > 10 % of the frames dropped ... */
#define STUTTER_DROP_MIN  15      /* ... and at least this many */
#define STUTTER_SETTLE_MS 2000    /* not counted: the first 2 s after a (re)start */

static int      g_bw, g_bh, g_bpic = -1;   /* render box the vf chain targets */
static int      g_armed, g_settled, g_flagged, g_pending, g_static_done, g_hevc, g_h;
static Uint32   g_win_ms, g_last_ms;
static int64_t  g_drop0;
static unsigned g_hash, g_warned[8];
static int      g_warned_n;

static void opt(mpv_handle *m, const char *k, const char *v) { mpv_set_option_string(m, k, v); }

static const char *font_dir(void) {
    static const char *dirs[] = {"/usr/share/pocketos/fonts", "assets/fonts", "frontend/assets/fonts", NULL};
    for (int i = 0; dirs[i]; ++i) {
        char probe[160];
        snprintf(probe, sizeof(probe), "%s/Inter-Regular.ttf", dirs[i]);
        if (access(probe, R_OK) == 0) return dirs[i];
    }
    return NULL;
}

void vp_perf_options(mpv_handle *m) {
    opt(m, "hwdec", "no");
    /* H.264 / HEVC try the VE first; a decoder that fails to open (not built,
     * libs missing, 10-bit, too large) falls through to software h264 / hevc. */
    const char *hw = getenv("POCKETOS_HWDEC");
    if (!hw || strcmp(hw, "0") != 0) opt(m, "vd", "h264_cedar,hevc_cedar");
    /* Decode on its own thread: a VE decode call blocks ~9 ms, and inline with
     * the filters it dropped ~20 % of 1080p30. 8 frames = 24 MB at 1080p. */
    opt(m, "vd-queue-enable", "yes");
    opt(m, "vd-queue-max-samples", "8");
    opt(m, "vd-queue-max-bytes", "32MiB");
    opt(m, "vd-lavc-threads", "4");         /* all four A53 cores; the UI thread mostly waits */
    opt(m, "vd-lavc-fast", "yes");
    opt(m, "framedrop", "vo");
    opt(m, "video-sync", "audio");
    opt(m, "sws-scaler", "fast-bilinear");  /* fallback path (box not known yet, odd SAR) */
    opt(m, "sws-fast", "yes");
    opt(m, "demuxer-max-bytes", "32MiB");   /* 1 GB RAM: default is 150 MiB forward */
    opt(m, "demuxer-max-back-bytes", "8MiB");
    opt(m, "audio-channels", "stereo");     /* two speakers / headphones: downmix 5.1 */
    /* Sidecar subtitles: any subtitle file in the same folder whose name starts
     * with the video's base name (movie.srt, movie.en.srt, movie.eng.forced.ass). */
    opt(m, "sub-auto", "fuzzy");
    opt(m, "sub-file-paths", "");
    /* No fontconfig on the device, and mpv 0.35 has no "sub-fonts-dir": libass only
     * gets fonts from <config-dir>/fonts, which mpv reads only with config on. So the
     * config dir is the parent of our fonts folder (/usr/share/pocketos: no mpv.conf
     * there) and the font provider is "none". Without this every text subtitle (SRT,
     * ASS) rendered as nothing. ASS styles naming other fonts fall back to Inter. */
    const char *fd = font_dir();
    const char *sub_font = "Inter";
    if (fd) {
        static char cdir[160];
        snprintf(cdir, sizeof(cdir), "%s", fd);
        char *sl = strrchr(cdir, '/');
        if (sl && sl != cdir) *sl = '\0'; else snprintf(cdir, sizeof(cdir), ".");
        opt(m, "config", "yes");
        opt(m, "config-dir", cdir);
    }
    opt(m, "sub-font-provider", "none");
    opt(m, "sub-font", sub_font);
    opt(m, "sub-ass-override", "force");
    opt(m, "sub-color", "#FFFFFFFF");
    opt(m, "sub-border-color", "#FF000000");
    opt(m, "sub-back-color", "#00000000");
    opt(m, "sub-border-size", "2.5");
}

void vp_perf_box(int w, int h, int pic_mode) {
    mpv_handle *m = vp_mpv();
    if (!m || (w == g_bw && h == g_bh && pic_mode == g_bpic)) return;
    g_bw = w; g_bh = h; g_bpic = pic_mode;
    /* Fit: inside the box; Fill: cover it, then crop to the box here (an oversized
     * frame made mpv's software output crop and rescale on the UI thread: Fill
     * lagged); Stretch: exact.
     * setsar=1 so mpv's own placement matches the scaled size and stays unscaled.
     * format=yuv420p first: 10-bit converts unscaled (720p 10-bit: 9 -> 30 fps),
     * and the UI thread only ever sees 8-bit 4:2:0 (a bgra filter output made
     * mpv's render path ~10x slower).
     * The box is the same for fullscreen and the preview (video_player.c): a new
     * vf rebuilds the chain, ~200-300 ms during which every libmpv call blocks.
     * Async, so the picture-mode change itself does not wait for it. */
    const char *fit = pic_mode == 1 ? ":force_original_aspect_ratio=increase"
                    : pic_mode == 2 ? "" : ":force_original_aspect_ratio=decrease";
    char vf[256], crop[48] = "";
    if (pic_mode == 1) snprintf(crop, sizeof(crop), ",crop=w=%d:h=%d", w & ~1, h & ~1);
    snprintf(vf, sizeof(vf),
             "lavfi=[format=yuv420p,scale=w=%d:h=%d%s:force_divisible_by=2:flags=fast_bilinear:threads=2%s,setsar=1]",
             w, h, fit, crop);
    char *val = vf;
    mpv_set_property_async(m, 0, "vf", MPV_FORMAT_STRING, &val);
}

static unsigned hash_path(const char *s) {
    unsigned h = 2166136261u;
    while (s && *s) h = (h ^ (unsigned char)*s++) * 16777619u;
    return h ? h : 1u;
}

void vp_perf_file_start(const char *path) {
    g_armed = g_flagged = g_pending = g_static_done = g_hevc = g_h = 0;
    g_hash = hash_path(path);
    mpv_handle *m = vp_mpv();
    if (m) mpv_set_property_string(m, "vd-lavc-skiploopfilter", "default");   /* full quality unless heavy */
}

static void flag(const char *why) {
    if (g_flagged) return;
    g_flagged = 1;
    g_armed = 0;
    fprintf(stderr, "[pocket-video:perf] may stutter: %s\n", why);
    for (int i = 0; i < g_warned_n; ++i)
        if (g_warned[i] == g_hash) return;   /* told once per video per session */
    g_warned[g_warned_n < 8 ? g_warned_n++ : (int)(g_hash % 8)] = g_hash;
    g_pending = 1;
}

static int64_t drops_now(mpv_handle *m) {
    int64_t vo = 0, dec = 0;
    mpv_get_property(m, "frame-drop-count", MPV_FORMAT_INT64, &vo);
    mpv_get_property(m, "decoder-frame-drop-count", MPV_FORMAT_INT64, &dec);
    return vo + dec;
}

static void flag(const char *why);

/* At load: heavy H.264 / HEVC drops the deblocking filter. The option only
 * applies to a new decoder, so the video track is re-selected once (before
 * the first frame is shown). */
static void on_loaded(mpv_handle *m) {
    char *codec = mpv_get_property_string(m, "current-tracks/video/codec");
    int64_t h = 0;
    double fps = 0.0;
    mpv_get_property(m, "current-tracks/video/demux-h", MPV_FORMAT_INT64, &h);
    mpv_get_property(m, "current-tracks/video/demux-fps", MPV_FORMAT_DOUBLE, &fps);
    g_h = (int)h;
    g_hevc = codec && strcmp(codec, "hevc") == 0;
    int h264 = codec && strcmp(codec, "h264") == 0;
    if (codec) mpv_free(codec);
    char *dec = mpv_get_property_string(m, "current-tracks/video/decoder-desc");
    int hw = dec && (strncmp(dec, "h264_cedar", 10) == 0 || strncmp(dec, "hevc_cedar", 10) == 0);
    fprintf(stderr, "[pocket-video:perf] decoder: %s\n", dec ? dec : "?");
    if (dec) mpv_free(dec);
    if (hw) return;                    /* VE: 1080p ~79 fps H.264, full quality */
    if (fps > 31.0 && h > 720) { flag("High frame rate above 720p"); }
    if ((h264 && h > 720) || (g_hevc && h >= 720)) {
        char *vid = mpv_get_property_string(m, "vid");
        mpv_set_property_string(m, "vd-lavc-skiploopfilter", "all");
        if (vid) {
            mpv_set_property_string(m, "vid", "no");
            mpv_set_property_string(m, "vid", vid);
            mpv_free(vid);
        }
    }
}

/* A (re)start of playback (load, seek, unpause after a cache wait) opens a
 * fresh 10 s window: seeks and cache refills are not the decoder's fault. */
void vp_perf_event(const mpv_event *ev) {
    mpv_handle *m = vp_mpv();
    if (!m || g_flagged) return;
    if (ev->event_id == MPV_EVENT_FILE_LOADED) {
        on_loaded(m);
    } else if (ev->event_id == MPV_EVENT_PLAYBACK_RESTART) {
        g_armed = 1;
        g_settled = 0;
        g_win_ms = 0;
        g_last_ms = SDL_GetTicks();
        g_drop0 = drops_now(m);
    } else if (ev->event_id == MPV_EVENT_SEEK) {
        g_armed = 0;
    }
}

/* HEVC 10-bit above 720p decodes at ~8-9 fps even without deblocking. */
static void static_check(mpv_handle *m) {
    char *pf = mpv_get_property_string(m, "video-params/pixelformat");
    if (!pf) return;   /* first frame not decoded yet */
    g_static_done = 1;
    if (g_hevc && g_h > 720 && (strstr(pf, "p10") || strstr(pf, "p12"))) flag("HEVC 10-bit above 720p");
    mpv_free(pf);
}

void vp_perf_tick(void) {
    mpv_handle *m = vp_mpv();
    if (!m || !g_armed || g_flagged) return;
    Uint32 now = SDL_GetTicks(), dt = now - g_last_ms;
    g_last_ms = now;
    if (vp_props_core_idle()) return;  /* paused or buffering */
    if (!g_static_done) static_check(m);
    g_win_ms += dt > 250 ? 250 : dt;   /* a long UI stall (sheet open, screen off) counts once */
    if (!g_settled) {
        /* Start-up drops pass: with the VE decoding, the CPU load is low and the
         * ondemand governor needs ~1 s to clock up (~20 drops, then none). */
        if (g_win_ms < STUTTER_SETTLE_MS) return;
        g_settled = 1;
        g_win_ms = 0;
        g_drop0 = drops_now(m);
        return;
    }
    if (g_win_ms < STUTTER_WINDOW_MS) return;
    g_armed = 0;
    double fps = 0.0;
    if (mpv_get_property(m, "container-fps", MPV_FORMAT_DOUBLE, &fps) < 0 || fps < 1.0) fps = 25.0;
    int64_t drops = drops_now(m) - g_drop0;
    double expected = fps * (double)g_win_ms / 1000.0;
    char why[96];
    snprintf(why, sizeof(why), "%lld of %.0f frames dropped", (long long)drops, expected);
    fprintf(stderr, "[pocket-video:perf] %u ms after the first 2 s: %s\n", (unsigned)g_win_ms, why);
    if (drops >= STUTTER_DROP_MIN && (double)drops * 100.0 > expected * STUTTER_DROP_PCT) flag(why);
}

/* Dev profiler on (core/prof.h): per second, the new frames shown, the
 * longest gap between two of them, and mpv's drops (vo + decoder). */
void vp_perf_stat(int fresh, int w, int h) {
    static Uint64 s_t0, s_last, s_gap, s_call;
    static int s_new, s_w, s_h, s_off;
    static int64_t s_vo, s_dec;
    mpv_handle *m = vp_mpv();
    if (!m) return;
    Uint64 now = prof_us();
    if (now - s_call > 500000) s_last = s_t0 = 0;   /* not on screen for a while: a new window */
    s_call = now;
    if (w != s_w || h != s_h) fprintf(stderr, "[vstat] box %dx%d -> %dx%d\n", s_w, s_h, w, h);
    s_w = w; s_h = h;
    if (fresh) {
        if (s_last && now - s_last > s_gap) s_gap = now - s_last;
        s_last = now;
        s_new++;
        int ow, oh;   /* a frame not scaled to the box: mpv rescales it on this thread */
        vp_props_out_size(&ow, &oh);
        if (ow != g_bw && oh != g_bh) s_off++;
    }
    if (!s_t0) s_t0 = now;
    if (now - s_t0 < 1000000) return;
    int64_t vo = 0, dec = 0;
    mpv_get_property(m, "frame-drop-count", MPV_FORMAT_INT64, &vo);
    mpv_get_property(m, "decoder-frame-drop-count", MPV_FORMAT_INT64, &dec);
    fprintf(stderr, "[vstat] %dx%d new %d in %.0f ms, max gap %.1f ms, off-box %d, drops vo +%lld dec +%lld\n", w, h, s_new,
            (double)(now - s_t0) / 1000.0, (double)s_gap / 1000.0, s_off, (long long)(vo - s_vo), (long long)(dec - s_dec));
    s_vo = vo; s_dec = dec;
    s_t0 = now; s_new = s_off = 0; s_gap = 0;
}

int video_player_take_stutter(void) {
    int p = g_pending;
    g_pending = 0;
    return p;
}
