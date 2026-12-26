/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/media/video_player.h"
#include "domains/media/video_player_priv.h"
#include "core/audio_out.h"
#include "core/dev_mode.h"
#include "core/prof.h"
#include "core/prefs.h"
#include "core/recents.h"
#include "core/companion.h"

#include <locale.h>
#include <mpv/client.h>
#include <mpv/render.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static mpv_handle         *g_mpv      = NULL;
static mpv_render_context *g_rctx     = NULL;
static SDL_Texture        *g_tex      = NULL;
static FILE               *g_log      = NULL;
static int                 g_active   = 0;
static double              g_speed    = 1.0;
static int                 g_pic_mode = 0;
static int                 g_loop_one = 0;
static int                 g_eof      = 0;
static double              g_vol      = 100.0;

static void vlog(const char *tag, const char *msg) {
    fprintf(stderr, "[pocket-video:%s] %s\n", tag, msg);
    if (g_log && ftell(g_log) > 256 * 1024) { fclose(g_log); g_log = fopen("/tmp/pocket-video.log", "w"); }   /* tmpfs: RAM */
    if (!g_log) g_log = fopen("/tmp/pocket-video.log", "a");
    if (g_log) { fprintf(g_log, "[%s] %s\n", tag, msg); fflush(g_log); }
}

/* A new frame wakes the UI loop (main.c waits on events while a video plays):
 * mpv calls this on its own thread; one SDL user event until the next render. */
static SDL_atomic_t g_wake_pending;
static Uint32       g_wake_type;

static void on_update(void *ud) {
    (void)ud;
    if (!g_wake_type || SDL_AtomicSet(&g_wake_pending, 1)) return;
    SDL_Event e;
    SDL_zero(e);
    e.type = g_wake_type;
    SDL_PushEvent(&e);
}

int video_player_event_driven(void) { return g_rctx != NULL && g_wake_type != 0 && g_wake_type != (Uint32)-1; }

static void ensure_init(void) {
    if (g_mpv) return;
    if (!g_wake_type) g_wake_type = SDL_RegisterEvents(1);   /* (Uint32)-1 = none left: full-rate loop */
    setlocale(LC_NUMERIC, "C");
    g_mpv = mpv_create();
    if (!g_mpv) { vlog("err", "mpv_create failed"); return; }
    mpv_request_log_messages(g_mpv, "warn");
    mpv_set_option_string(g_mpv, "vo", "libmpv");
    vp_perf_options(g_mpv);   /* A133P decode / scale profile, sidecar subtitles */
    mpv_set_option_string(g_mpv, "keep-open", "yes");
    mpv_set_option_string(g_mpv, "audio-client-name", "pocketos");
    mpv_set_option_string(g_mpv, "volume-max", "150");   /* settings > sound > louder than 100 */
    /* settings > games & apps > videos start: positions only (never volume/speed/tracks) */
    char dir[600], wl[640];
    prefs_dir(dir, sizeof(dir));
    if (dir[0]) {
        snprintf(wl, sizeof(wl), "%.600s/watch_later", dir);
        mpv_set_option_string(g_mpv, "watch-later-directory", wl);
    }
    mpv_set_option_string(g_mpv, "watch-later-options", "start");
    if (mpv_initialize(g_mpv) < 0) {
        vlog("err", "mpv_initialize failed");
        mpv_destroy(g_mpv);
        g_mpv = NULL;
        return;
    }
    vp_tracks_observe(g_mpv);
    vp_props_observe(g_mpv);
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, (void *)MPV_RENDER_API_TYPE_SW},
        {MPV_RENDER_PARAM_INVALID, NULL}
    };
    if (mpv_render_context_create(&g_rctx, g_mpv, params) < 0) {
        vlog("err", "mpv_render_context_create(SW) failed");
        mpv_terminate_destroy(g_mpv);
        g_mpv = NULL;
        g_rctx = NULL;
        return;
    }
    mpv_render_context_set_update_callback(g_rctx, on_update, NULL);
}

static void drain_events(void) {
    if (!g_mpv) return;
    for (;;) {
        mpv_event *ev = mpv_wait_event(g_mpv, 0);
        if (ev->event_id == MPV_EVENT_NONE) break;
        vp_tracks_event(ev);
        vp_props_event(ev);
        vp_info_event(ev);
        int end = vp_props_take_eof();   /* only the current file's (video_props.c) */
        if (end) g_eof = end;
        vp_perf_event(ev);
        if (ev->event_id == MPV_EVENT_LOG_MESSAGE) {
            mpv_event_log_message *m = (mpv_event_log_message *)ev->data;
            if (m && m->text) {
                char buf[256];
                snprintf(buf, sizeof(buf), "[%s] %.220s", m->prefix ? m->prefix : "mpv", m->text);
                char *nl = strchr(buf, '\n');
                if (nl) *nl = '\0';
                vlog(m->level ? m->level : "log", buf);
            }
        } else if (ev->event_id == MPV_EVENT_FILE_LOADED) {
            int pause = 0;
            mpv_set_property_async(g_mpv, 0, "pause", MPV_FORMAT_FLAG, &pause);
            mpv_set_property_async(g_mpv, 0, "volume", MPV_FORMAT_DOUBLE, &g_vol);   /* never a resumed level */
            mpv_set_property_async(g_mpv, 0, "speed", MPV_FORMAT_DOUBLE, &g_speed);
            vlog("info", "file loaded -> unpaused");
        } else if (ev->event_id == MPV_EVENT_END_FILE) {   /* could not play: media_video_poll toasts */
            mpv_event_end_file *ef = (mpv_event_end_file *)ev->data;
            if (ef && ef->reason == MPV_END_FILE_REASON_ERROR) vlog("err", mpv_error_string(ef->error));
        }
    }
}

static void apply_picture_props(void) {
    if (!g_mpv) return;
    double ps = 0.0;   /* Fill is cropped in the filter (vp_perf_box): no panscan */
    mpv_set_property_async(g_mpv, 0, "panscan", MPV_FORMAT_DOUBLE, &ps);
    mpv_set_property_string(g_mpv, "keepaspect", (g_pic_mode == 2) ? "no" : "yes");
}

int video_player_active(void) { return g_active && g_mpv != NULL; }
mpv_handle *vp_mpv(void) { return g_mpv; }
int vp_active(void) { return video_player_active(); }

/* Remember (or forget, near the end) where the current file stopped. */
static void save_position(void) {
    if (!g_mpv || !g_active || dev_snapshot_active()) return;
    double pos = 0.0, dur = 0.0;
    int have = mpv_get_property(g_mpv, "time-pos", MPV_FORMAT_DOUBLE, &pos) == 0;
    mpv_get_property(g_mpv, "duration", MPV_FORMAT_DOUBLE, &dur);
    const char *near_end[] = {"delete-watch-later-config", NULL};
    const char *keep[] = {"write-watch-later-config", NULL};
    int done = g_eof || (dur > 0.0 && pos > dur - 10.0);
    mpv_command(g_mpv, (done || !have || pos < 5.0) ? near_end : keep);
    char *path = mpv_get_property_string(g_mpv, "path");   /* recent activity: continue watching */
    if (path) {
        vt_save(path);
        if (done) recents_progress(REC_VIDEO, path, RECENTS_PROG_DONE);
        else if (have && dur > 0.0) recents_progress(REC_VIDEO, path, pos < 5.0 ? 0 : (int)(pos * 1000.0 / dur));
        mpv_free(path);
    }
}

void video_player_play(const char *path, int vol_percent) {
    if (!path || !path[0]) { vlog("err", "empty video path"); return; }
    ensure_init();
    if (!g_mpv) return;
    vlog("load", path);
    audio_out_take();  /* bluetooth: the sink's single stream is the video's (core/audio_out.h) */
    save_position();   /* the file being replaced */
    vt_reset();
    g_eof = 0;
    g_vol = (double)vol_percent;
    mpv_set_property(g_mpv, "volume", MPV_FORMAT_DOUBLE, &g_vol);
    mpv_set_property_string(g_mpv, "resume-playback", prefs_get()->video_resume ? "no" : "yes");
    int pause = 0;
    mpv_set_property(g_mpv, "pause", MPV_FORMAT_FLAG, &pause);
    mpv_set_property_async(g_mpv, 0, "speed", MPV_FORMAT_DOUBLE, &g_speed);
    apply_picture_props();
    mpv_set_property_string(g_mpv, "loop-file", g_loop_one ? "inf" : "no");
    vp_tracks_file_start(path);   /* this video's subtitle / audio choices */
    vp_perf_file_start(path);
    char at[32] = "";
    int web = 0, len = 0;   /* a browser showed it since: go on there */
    if (!prefs_get()->video_resume && companion_place('V', path, vp_last_here(path), &web, &len) && (len <= 0 || web < len - 10)) snprintf(at, sizeof(at), "start=%d", web);
    const char *cmd[] = {"loadfile", path, "replace", at[0] ? at : NULL, NULL};
    if (at[0]) mpv_set_property_string(g_mpv, "resume-playback", "no");
    vp_props_file_start();
    int err = mpv_command(g_mpv, cmd);
    if (err < 0) { vlog("err", mpv_error_string(err)); g_eof = 2; }
    g_active = 1;
}

void video_player_toggle_pause(void) {
    if (!g_mpv || !g_active) return;
    const char *cmd[] = {"cycle", "pause", NULL};
    mpv_command_async(g_mpv, 0, cmd);
}

void video_player_seek(int delta_sec) {
    if (!g_mpv || !g_active) return;
    char s[32];
    snprintf(s, sizeof(s), "%d", delta_sec);
    const char *cmd[] = {"seek", s, "relative", NULL};
    mpv_command_async(g_mpv, 0, cmd);
}

void video_player_cycle_sub(void) {
    if (!g_mpv || !g_active) return;
    const char *cmd[] = {"cycle", "sub", NULL};
    mpv_command_async(g_mpv, 0, cmd);
}

void video_player_cycle_audio(void) {
    if (!g_mpv || !g_active) return;
    const char *cmd[] = {"cycle", "audio", NULL};
    mpv_command_async(g_mpv, 0, cmd);
}

void video_player_set_vol(int vol_percent) {
    if (!g_mpv || !g_active) return;
    if (vol_percent < 0) vol_percent = 0;
    if (vol_percent > 150) vol_percent = 150;
    g_vol = (double)vol_percent;
    mpv_set_property_async(g_mpv, 0, "volume", MPV_FORMAT_DOUBLE, &g_vol);
}

void video_player_set_speed(double rate) {
    g_speed = rate;
    if (g_mpv) mpv_set_property_async(g_mpv, 0, "speed", MPV_FORMAT_DOUBLE, &g_speed);
}

void video_player_set_picture(int mode) {
    g_pic_mode = mode;
    apply_picture_props();
}

void video_player_set_loop(int loop_one) {
    g_loop_one = loop_one ? 1 : 0;
    if (g_mpv) mpv_set_property_string(g_mpv, "loop-file", g_loop_one ? "inf" : "no");
}

void video_player_stop_playback(void) {
    if (!g_mpv || !g_active) return;
    int pause = 1;
    mpv_set_property_async(g_mpv, 0, "pause", MPV_FORMAT_FLAG, &pause);
    const char *cmd[] = {"seek", "0", "absolute", NULL};
    mpv_command_async(g_mpv, 0, cmd);
    g_eof = 0;
}

int video_player_take_eof(void) {
    int e = g_eof;
    g_eof = 0;
    return e;
}

void video_player_get_time(int *pos_sec, int *dur_sec) {
    if (!g_mpv || !g_active) return;
    drain_events();   /* observed values; also while the video is not on screen */
    vp_props_time(pos_sec, dur_sec);
}

/* One render target for both views (video_perf.c, vp_perf_box): mpv always
 * scales to the fullscreen box in its filter thread and renders 1024x768
 * here. Fullscreen copies it 1:1; the Video Controls preview scales the
 * picture part of it down in SDL. Re-targeting mpv per view rebuilt its filter
 * chain on every fullscreen toggle: ~200-300 ms with the UI thread blocked
 * (every libmpv call waits for the core) and the video stalled. */
#define VP_BOX_W 1024
#define VP_BOX_H 768

static int g_margins = -1;     /* sub-use-margins as last set */

static void black(SDL_Renderer *r, int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) return;
    SDL_Rect q = {x, y, w, h};
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderFillRect(r, &q);
}

void video_player_render(SDL_Renderer *r, int x, int y, int w, int h) {
    if (!g_rctx || !g_active || w <= 0 || h <= 0) return;
    drain_events();

    int created = 0;
    if (!g_tex) {
        /* RGB888 = 32-bit xRGB (same byte layout as mpv's bgr0) with no alpha channel,
         * so SDL_RenderCopy forces A=0xFF on the ARGB8888 /dev/fb0 framebuffer (mpv's
         * bgr0 subtitle blender leaves byte 3 = 0, which Allwinner DE2 displays as black). */
        g_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, VP_BOX_W, VP_BOX_H);
        if (!g_tex) { black(r, x, y, w, h); return; }
        SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(g_tex, SDL_ScaleModeLinear);   /* preview: 1024 -> ~700 px */
        created = 1;
    }
    vp_perf_box(VP_BOX_W, VP_BOX_H, g_pic_mode);   /* scale in mpv's filter thread, not here */
    const int full = (w == VP_BOX_W && h == VP_BOX_H);
    if (full != g_margins) {   /* text subtitles in the black bars in fullscreen; on the picture in the preview */
        g_margins = full;
        mpv_set_property_async(g_mpv, 0, "sub-use-margins", MPV_FORMAT_STRING, &(char *){full ? "yes" : "no"});
    }

    Uint64 t0 = prof_on() ? prof_us() : 0;
    SDL_AtomicSet(&g_wake_pending, 0);   /* before update: a later frame wakes the loop again */
    uint64_t flags = mpv_render_context_update(g_rctx);
    int fresh = created || (flags & MPV_RENDER_UPDATE_FRAME);
    if (fresh) {
        void *pixels = NULL;
        int pitch = 0;
        if (SDL_LockTexture(g_tex, NULL, &pixels, &pitch) == 0) {
            int size[2] = {VP_BOX_W, VP_BOX_H};
            size_t stride = (size_t)pitch;
            int block = 0;   /* the UI loop paces itself; never stall input on a frame's target time */
            mpv_render_param rparams[] = {
                {MPV_RENDER_PARAM_SW_SIZE, size},
                {MPV_RENDER_PARAM_SW_FORMAT, (void *)"bgr0"},   /* not bgra: see the texture comment */
                {MPV_RENDER_PARAM_SW_STRIDE, &stride},
                {MPV_RENDER_PARAM_SW_POINTER, pixels},
                {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &block},
                {MPV_RENDER_PARAM_INVALID, NULL}
            };
            mpv_render_context_render(g_rctx, rparams);
            vt_grab(pixels, VP_BOX_W, VP_BOX_H, pitch);
            SDL_UnlockTexture(g_tex);
            mpv_render_context_report_swap(g_rctx);
        }
    }
    Uint64 t1 = t0 ? prof_us() : 0;
    if (full) {
        SDL_Rect dst = {x, y, w, h};
        SDL_RenderCopy(r, g_tex, NULL, &dst);
    } else {
        /* the picture part of the box (mpv centres the scaled frame), fitted into w x h */
        int ow, oh;
        vp_props_out_size(&ow, &oh);
        int pw = ow > 0 && ow <= VP_BOX_W ? ow : VP_BOX_W;
        int ph = oh > 0 && oh <= VP_BOX_H ? oh : VP_BOX_H;
        SDL_Rect src = {(VP_BOX_W - pw) / 2, (VP_BOX_H - ph) / 2, pw, ph};
        int dw = w, dh = (int)((long)ph * w / pw);
        if (dh > h) { dh = h; dw = (int)((long)pw * h / ph); }
        SDL_Rect dst = {x + (w - dw) / 2, y + (h - dh) / 2, dw, dh};
        black(r, x, y, w, dst.y - y);
        black(r, x, dst.y + dh, w, y + h - dst.y - dh);
        black(r, x, dst.y, dst.x - x, dh);
        black(r, dst.x + dw, dst.y, x + w - dst.x - dw, dh);
        SDL_RenderCopy(r, g_tex, &src, &dst);
    }
    if (t0) {   /* dev profiler (core/prof.h): one line a second while a video plays */
        Uint64 t2 = prof_us();
        prof_add("mpv", t1 - t0);
        prof_add("vcopy", t2 - t1);
        prof_steady(full ? "video fullscreen" : "video preview");
        vp_perf_stat(fresh, w, h);
    }
    vp_perf_tick();
}

/* Output route changed (bluetooth audio): reopen the audio output on the new ALSA
 * "default" without touching playback state. */
void video_player_reload_audio(void) {
    if (!g_mpv || !g_active) return;
    const char *cmd[] = {"ao-reload", NULL};
    mpv_command_async(g_mpv, 0, cmd);
}

void video_player_stop(void) {
    if (g_active && g_mpv) {
        save_position();
        vp_tracks_stop();
        const char *cmd[] = {"stop", NULL};
        mpv_command(g_mpv, cmd);
        g_active = 0;
        audio_out_give();
    }
    g_eof = 0;
    if (g_tex) { SDL_DestroyTexture(g_tex); g_tex = NULL; }
    g_margins = -1;
    if (g_log) { fclose(g_log); g_log = NULL; }
}
