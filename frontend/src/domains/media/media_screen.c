/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/media/media_screen.h"
#include "domains/media/media_browse.h"
#include "domains/media/media_session.h"
#include "domains/media/media_session_priv.h"
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "domains/media/media_pl.h"
#include "domains/media/media_vsheet.h"
#include "domains/media/video_player.h"
#include "core/recents.h"
#include "core/rescan.h"
#include "core/ui.h"
#include "domains/media/media_library.h"

#include <stdio.h>
#include <string.h>

media_ui_t g_mui;

static int g_seek_peek;   /* the overlay is up only because of a seek that started with it hidden */
static void flash_hud(void) { g_mui.hud_until = SDL_GetTicks() + 2800u; g_seek_peek = 0; }
/* Fullscreen seek (user decision 2026-12-12): with the overlay hidden, a seek shows it
 * only while seeking and hides it ~0.5 s after the last step (held keys repeat every
 * ~90 ms, so it stays up while held). With the overlay already up: the normal 2.8 s. */
static void seek_hud(void) {
    Uint32 now = SDL_GetTicks();
    if (g_seek_peek || SDL_TICKS_PASSED(now, g_mui.hud_until)) {   /* hidden, or already a seek peek */
        g_seek_peek = 1;
        g_mui.hud_until = now + 500u;
    } else flash_hud();
}
static void toggle_play(int is_music) { if (is_music) media_session_cmd("TOGGLE"); else media_video_toggle(); }
/* L1 / R1. Repeat off: the queue does not wrap (the daemon refuses NEXT on the
 * last track), so say so instead of doing nothing. */
static void step_item(app_ctx_t *ctx, int is_music, int d) {
    const media_player_prefs_t *pr = media_prefs_get();
    int idx = is_music ? media_session_status()->index : media_vq_index();
    int cnt = is_music ? media_session_status()->count : media_vq_count();
    if (d > 0 && pr->repeat == REPEAT_OFF && !((is_music || media_video_queued()) && pr->shuffle) && idx + 1 >= cnt) {
        shell_toast(ctx, is_music ? "Last song" : "Last video", 0);
        return;
    }
    if (is_music) media_session_cmd(d > 0 ? "NEXT" : "PREV"); else media_video_step(d);
}
static int has_current(int m) { return m ? media_session_status()->title[0] != '\0' : (media_session_video_active() || media_video_stopped()); }

/* D15 (user decision 2026-12-13): leaving Video Controls / fullscreen (B to the
 * library or back, Home, another app) pauses a playing video; showing the player
 * again plays on from the same spot. Screen off keeps its own setting (shell_power.c). */
static app_ctx_t *g_ctx;
static int g_vplayer;   /* the video player was the last thing this screen drew */
static void left_player(void) {
    if (!g_vplayer) return;
    g_vplayer = 0;
    media_video_pause_on_leave();
}
void media_screen_leave_check(void) {
    if (g_vplayer && g_ctx && shell_current(g_ctx) != DOMAIN_MEDIA) left_player();
}

static void on_enter(app_ctx_t *ctx, domain_id_t from) {
    (void)from;
    g_ctx = ctx;
    media_session_sync();
    media_browse_invalidate();
    g_mui.queue_open = 0; g_mui.sheet.kind = MEDIA_SHEET_NONE;
    media_vsheet_close();
    g_mui.vs_from_opt = 0;
    media_plui_close();
}

/* Options › add to playlist… (the current song) / save queue as playlist. */
static void want_playlist(int what) {
    const music_status_t *ms = media_session_status();
    if (what == 2) media_plui_name_new("q", "the queue");
    else media_plui_pick("c", ms->title[0] ? ms->title : "this song", media_session_lib_index());
}

/* Up on a song: favorite on / off, with a toast. */
static void music_like(app_ctx_t *ctx) {
    media_liked_toggle();
    shell_toast(ctx, media_liked_current() ? "Added to liked songs" : "Removed from liked songs", 0);
}

/* Up Next, the options sheet and the track sheets leave fullscreen: they need the hint bar. */
static void open_queue(app_ctx_t *ctx, int is_music) { shell_set_fullscreen(ctx, 0); media_queue_open(is_music); }

/* Music Now Playing (docs/ux/01-media-apps.md §2.2.1): no focus, one button
 * per action and the key deck is its legend. A play/pause, Left/Right
 * -10 s / +10 s, Up favorite, Down Up Next; F1 / F2, X, Y, L1/R1, L2/R2 and
 * B in on_action. */
static void music_nav(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_CONFIRM) toggle_play(1);
    else if (act == ACT_LEFT || act == ACT_RIGHT) media_session_seek(act == ACT_RIGHT ? +10 : -10);
    else if (act == ACT_UP) music_like(ctx);
    else if (act == ACT_DOWN) open_queue(ctx, 1);
}

/* F1 shuffle / F2 repeat, with a toast. */
static void music_fkey(app_ctx_t *ctx, int f2) {
    char t[48], v[16];
    const media_player_prefs_t *pr = media_prefs_get();
    if (f2) { media_repeat_cycle(); kb_lower(v, sizeof(v), media_repeat_label(pr->repeat)); snprintf(t, sizeof(t), "Repeat %s", v); }
    else { media_shuffle_toggle(); snprintf(t, sizeof(t), "Shuffle %s", pr->shuffle ? "on" : "off"); }
    shell_toast(ctx, t, 0);
}

/* Stop: unload and stay on Video Controls in the stopped state (§3.2.1). */
/* Play from the stopped state (full = and go fullscreen). */
static void video_play(app_ctx_t *ctx, int full) {
    if (!media_video_resume()) { shell_toast(ctx, "Video not found", 1); return; }
    if (full) { shell_set_fullscreen(ctx, 1); flash_hud(); }
}

/* F1 speed / F2 aspect: both states (prefs, applied when playback starts). */
static void video_fkey(app_ctx_t *ctx, int f2) {
    char t[48], v[24];
    if (f2) { media_pic_cycle(); kb_lower(v, sizeof(v), media_pic_label()); snprintf(t, sizeof(t), "Aspect %s", v); }
    else {
        static const double rates[5] = {0.5, 1.0, 1.5, 2.0, 2.5};
        media_speed_cycle();
        snprintf(t, sizeof(t), "Speed %.2f\xC3\x97", rates[media_speed_cur()]);
    }
    shell_toast(ctx, t, 0);
}

/* Video Controls (docs/ux/01-media-apps.md §3.2.2): no focus, the same deck
 * as a song: A play/pause, Left/Right -10 s / +10 s, Up subtitles, Down Up
 * Next (the audio track is an options row); F1 speed, F2 aspect; X, Y, L1/R1,
 * L2/R2 and B in on_action. */
static void video_nav(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_CONFIRM) toggle_play(0);
    else if (act == ACT_LEFT || act == ACT_RIGHT) media_session_seek(act == ACT_RIGHT ? +10 : -10);
    else if (act == ACT_UP) media_vsheet_open(VSHEET_SUBS);
    else if (act == ACT_DOWN) open_queue(ctx, 0);
}

static void on_action(app_ctx_t *ctx, input_action_t act) {
    if (media_plui_active()) { media_plui_on_action(ctx, act); return; }
    if (media_session_browse()) { media_browse_on_action(ctx, act); return; }
    int is_music = (media_session_tab() == MEDIA_TAB_MUSIC);
    if (!media_vsheet_active() && g_mui.sheet.kind == MEDIA_SHEET_NONE && !g_mui.queue_open) media_pad_press(act);
    if (act == ACT_R3) {   /* R3 (right stick click): stop, music and video (user decision) */
        if (is_music && media_remote_home(ctx)) return;   /* a browser plays: R3 brings the sound back */
        if (has_current(is_music) && (is_music || !media_video_stopped())) {
            g_mui.queue_open = 0; g_mui.sheet.kind = MEDIA_SHEET_NONE;
            shell_set_fullscreen(ctx, 0);
            media_stop_active();
            if (!is_music) {
                if (!media_session_from_browse() && shell_has_return(ctx)) shell_back(ctx);
                else { media_session_set_browse(1); media_browse_invalidate(); }
            }
            shell_toast(ctx, "Stopped", 0);
        }
        return;
    }
    if (!has_current(is_music)) {
        if (act == ACT_CONFIRM) { media_session_set_browse(1); media_browse_invalidate(); }
        else if (act == ACT_BACK) shell_back(ctx);
        return;
    }
    if (media_vsheet_active()) {
        media_vsheet_on_action(ctx, act);
        /* opened from options: closing it (B, or A on an audio track) returns there, cursor kept; Y closes all */
        if (!media_vsheet_active() && g_mui.vs_from_opt) {
            g_mui.vs_from_opt = 0;
            if (act != ACT_SEC) g_mui.sheet.kind = MEDIA_SHEET_OPTIONS;
        }
        return;
    }
    if (g_mui.sheet.kind != MEDIA_SHEET_NONE) {
        media_sheet_on_action(&g_mui.sheet, ctx, act);
        if (g_mui.sheet.want_vsheet) {
            media_vsheet_open(g_mui.sheet.want_vsheet == 1 ? VSHEET_SUBS : VSHEET_AUDIO);
            g_mui.sheet.want_vsheet = 0;
            g_mui.vs_from_opt = 1;
        }
        if (g_mui.sheet.want_queue) { g_mui.sheet.want_queue = 0; media_queue_open(is_music); }
        if (g_mui.sheet.want_pl) { want_playlist(g_mui.sheet.want_pl); g_mui.sheet.want_pl = 0; }
        if (g_mui.sheet.want_viz) { g_mui.sheet.want_viz = 0; shell_set_fullscreen(ctx, 1); flash_hud(); }
        return;
    }
    if (g_mui.queue_open) { media_queue_on_action(ctx, act, is_music); return; }
    if (act == ACT_BACK) {
        if (shell_is_fullscreen(ctx)) {   /* Video: B hides controls first, then exits; Music: B exits at once */
            if (!is_music && !SDL_TICKS_PASSED(SDL_GetTicks(), g_mui.hud_until)) g_mui.hud_until = 0;
            else shell_set_fullscreen(ctx, 0);
            return;
        }
        if (!is_music) left_player();
        if (media_session_from_browse()) { media_session_set_from_browse(0); media_session_set_browse(1); media_browse_invalidate(); return; }
        shell_back(ctx);
        return;
    }
    if (act == ACT_F1 || act == ACT_F2) {
        if (is_music) music_fkey(ctx, act == ACT_F2); else video_fkey(ctx, act == ACT_F2);
        flash_hud();
        return;
    }
    if (!is_music && media_video_stopped()) {   /* stopped (§3.2.1): A / X / play start it; seek and tracks need a file */
        if (act == ACT_CONFIRM || act == ACT_CTX || act == ACT_PLAY_PAUSE) { video_play(ctx, act == ACT_CTX); return; }
        if (act == ACT_DOWN) { open_queue(ctx, 0); return; }
        if (act == ACT_UP || act == ACT_LEFT || act == ACT_RIGHT) return;
        if (act == ACT_L1 || act == ACT_R1) { if (media_vq_count() > 1) step_item(ctx, 0, act == ACT_R1 ? +1 : -1); return; }
        if (act == ACT_L2 || act == ACT_R2) return;
    }
    if (act == ACT_CTX)        { shell_set_fullscreen(ctx, !shell_is_fullscreen(ctx)); flash_hud(); return; }
    if (act == ACT_PLAY_PAUSE) { toggle_play(is_music); flash_hud(); return; }
    if (act == ACT_L1 || act == ACT_R1) { step_item(ctx, is_music, act == ACT_R1 ? +1 : -1); flash_hud(); return; }
    if (act == ACT_L2 || act == ACT_R2) {
        /* big seek (user decision 2026-12-12): music 30 s, video 60 s; Left / Right stay 10 s */
        int big = is_music ? 30 : 60;
        media_session_seek(act == ACT_R2 ? +big : -big);
        if (shell_is_fullscreen(ctx)) seek_hud(); else flash_hud();
        return;
    }
    if (shell_is_fullscreen(ctx)) {
        if (act == ACT_LEFT || act == ACT_RIGHT) seek_hud(); else flash_hud();
        if (act == ACT_CONFIRM) toggle_play(is_music);
        else if (act == ACT_LEFT || act == ACT_RIGHT) media_session_seek(act == ACT_RIGHT ? +10 : -10);
        else if (act == ACT_SEC) { shell_set_fullscreen(ctx, 0); media_sheet_open(&g_mui.sheet, MEDIA_SHEET_OPTIONS); }
        else if (is_music && act == ACT_UP) {
            media_viz_style_t next = (media_viz_style_t)(((int)media_viz_style_get() + 1) % VIZ_COUNT);
            media_viz_style_set(next);
            char low[48], msg[72];
            kb_copy(low, sizeof(low), media_viz_style_name(next));
            snprintf(msg, sizeof(msg), "Visualiser: %s", low);
            shell_toast(ctx, msg, 0);
        }
        else if (act == ACT_DOWN) open_queue(ctx, is_music);
        else if (act == ACT_UP) { shell_set_fullscreen(ctx, 0); media_vsheet_open(VSHEET_SUBS); }   /* video: subtitles */
        return;
    }
    if (act == ACT_SEC) {
        media_sheet_open(&g_mui.sheet, MEDIA_SHEET_OPTIONS);   /* Y: the menu, music and video (user decision) */
        return;
    }
    if (is_music) music_nav(ctx, act); else video_nav(ctx, act);
}

/* B is a verb like everywhere else: "home" when it lands on Home's main row, else "back". */
static const char *back_label(const app_ctx_t *ctx) {
    return !media_session_from_browse() && shell_b_lands_home(ctx) ? "Home" : "Back";
}

static void render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (video_player_take_stutter()) shell_toast(ctx, "This video may stutter on this device", 0);
    int pl = media_plui_active();
    g_ctx = ctx;
    int vplayer = !media_session_browse() && media_session_tab() == MEDIA_TAB_VIDEO && has_current(0);
    if (vplayer) { g_vplayer = 1; media_video_resume_on_return(); }
    else left_player();   /* the library, or the music player took over */
    if (media_session_browse()) {
        if (pl) kb_focus_suppress(1);
        media_browse_render(ctx, r);
        if (pl) { kb_focus_suppress(0); media_plui_render(ctx, r); }
        return;
    }
    int is_music = (media_session_tab() == MEDIA_TAB_MUSIC);
    int overlay = pl || g_mui.queue_open || g_mui.sheet.kind != MEDIA_SHEET_NONE || media_vsheet_active();
    if (overlay) kb_focus_suppress(1); /* one focus at a time: the sheet's */
    if (shell_is_fullscreen(ctx)) media_hud_render(ctx, r, is_music);
    else if ((g_mui.queue_open || g_mui.sheet.kind != MEDIA_SHEET_NONE || (ui_dots() && media_vsheet_active())) && ui_console()) { /* dimmed wallpaper sits cleanly behind sheet */ }
    else if (!has_current(is_music)) media_idle_render(ctx, r, is_music, back_label(ctx));
    else if (is_music) media_now_render(ctx, r, back_label(ctx));
    else media_vctl_render(ctx, r, back_label(ctx));
    if (overlay) kb_focus_suppress(0);
    if (g_mui.queue_open) media_queue_render(ctx, r, is_music);
    media_sheet_render(&g_mui.sheet, ctx, r);
    media_vsheet_render(ctx, r);
    media_plui_render(ctx, r);
}

/* A sheet opened from options: B goes back there, Y closes everything. */
static const char *sub_hint(const char *h, int from_options) {
    static char b[200];
    const char *p = h && from_options ? strstr(h, "[B] Close") : NULL;
    if (!p) return h;
    snprintf(b, sizeof(b), "%.*s[Y] Close  [B] Back%s", (int)(p - h), h, p + 9);
    return b;
}

static const char *hint_text(const app_ctx_t *ctx) {
    if (media_plui_active()) return media_plui_hint();
    if (media_session_browse()) return media_browse_hint(ctx);
    int is_music = (media_session_tab() == MEDIA_TAB_MUSIC);
    int idle = !has_current(is_music), down = is_music && idle && !media_session_connected();
    if (idle && ui_dots() && !down) return md_player_hint(back_label(ctx), 1, 0, is_music && media_remote_on());
    if (idle && ui_console() && !down) return "";   /* the controller is the legend (media_pad.c) */
    if (idle) return shell_hint_home(ctx, "[A] Open Library  [B] Back");
    const char *vh = media_vsheet_hint();
    if (vh) return sub_hint(vh, g_mui.vs_from_opt);
    const char *sh = media_sheet_hint(&g_mui.sheet);
    if (sh) return sub_hint(sh, g_mui.sheet.from_options);
    if (g_mui.queue_open) return media_queue_hint(is_music);
    if (ui_dots() && !shell_is_fullscreen(ctx)) return md_player_hint(back_label(ctx), 0, is_music || !media_video_stopped(), is_music && media_remote_on());
    if (shell_is_fullscreen(ctx) || ui_console()) return "";   /* no hint bar: the overlay or the controller is the legend */
    /* the deck shows the rest; these four are the same on a song and a video */
    static char h[160];
    if (!is_music && media_video_stopped()) snprintf(h, sizeof(h), "[A] Play  [X] Fullscreen  [Y] Options  [B] %s", back_label(ctx));
    else snprintf(h, sizeof(h), "[X] Fullscreen  [Y] Options  [R3] %s  [B] %s", is_music && media_remote_on() ? "Play Here" : "Stop", back_label(ctx));
    return h;
}

static int media_modal_open(const app_ctx_t *ctx) {
    (void)ctx;
    return media_plui_active() || g_mui.sheet.kind != MEDIA_SHEET_NONE || g_mui.queue_open || media_vsheet_active();
}

static const char *media_breadcrumb(const app_ctx_t *ctx) {
    if (media_session_browse()) return media_browse_crumb(ctx);
    if (media_session_tab() == MEDIA_TAB_MUSIC) return "Music / Now Playing";
    const char *t = (media_session_video_active() || media_video_stopped()) ? media_video_title(-1) : NULL;
    if (!t || !t[0]) return "Video / Controls";
    static char c[120];
    snprintf(c, sizeof(c), "Video / %.100s", t); /* the shell ellipsises long crumbs */
    return c;
}

static const char *media_badge(const app_ctx_t *ctx) {
    (void)ctx;
    if (media_session_browse() || media_session_tab() == MEDIA_TAB_MUSIC || !media_session_video_active()) return NULL;
    const char *m = media_video_meta(-1), *p = m ? strrchr(m, ' ') : NULL;
    return (p && p[1]) ? p + 1 : NULL;
}

/* The players show their own position (status line, queue key): no meta here. */
static const char *media_hint_meta(const app_ctx_t *ctx) {
    if (ui_dots() && media_plui_active()) return NULL;   /* the page under the panel has no say now */
    return media_session_browse() ? media_browse_meta(ctx) : ui_dots() && media_modal_open(ctx) ? md_sheet_meta() : NULL;
}

static int media_bare(const app_ctx_t *ctx) { (void)ctx; return ui_dots(); }

static const screen_vtable_t g_vtable = {
    .id = DOMAIN_MEDIA, .name = "Media", .on_enter = on_enter,
    .on_action = on_action, .render = render, .hint_text = hint_text,
    .breadcrumb = media_breadcrumb, .modal_open = media_modal_open,
    .badge = media_badge, .bare = media_bare, .hint_meta = media_hint_meta,
};
static void media_rescan(void) {
    media_session_cmd("RESCAN");   /* pocket-musicd scans the music folders again */
    media_lib_rescan_videos();
    media_video_relocate();
}

const screen_vtable_t *media_screen_vtable(void) {
    recents_set_art(REC_MUSIC, media_recent_art);   /* home's continue card */
    rescan_register(media_rescan);                    /* music › options › rescan */
    recents_set_art(REC_VIDEO, media_recent_art);
    return &g_vtable;
}

int media_screen_viz_visible(const app_ctx_t *ctx) {
    if (!shell_is_fullscreen(ctx) || media_session_browse() || media_session_tab() != MEDIA_TAB_MUSIC) return 0;
    media_display_mode_t dm = media_display_mode_get();
    return (dm == DISP_ART_VIZ || dm == DISP_VIZ) && media_session_status()->playing;
}

/* Music playing: 4 wakes a second while a player screen shows the moving time,
 * else 1 a second (other screens show at most a mini bar). A loaded video: new
 * frames wake the loop; 250 ms for the timecode while it plays; paused, only
 * the auto-hiding fullscreen controls need a wake. */
static int wait_ms(const app_ctx_t *ctx, domain_id_t cur, int music_playing, int game) {
    if (cur != DOMAIN_MEDIA) left_player();   /* Home / another app: at once, not at the next sync */
    int player = cur == DOMAIN_MEDIA && !media_session_browse();
    int ms = !music_playing ? 1000 : (game && cur == DOMAIN_GAMES) ? 500 : player ? 250 : 1000;
    if (!video_player_active()) return ms;
    if (media_prefs_get()->video_playing) return ms < 250 ? ms : 250;
    return shell_is_fullscreen(ctx) && !SDL_TICKS_PASSED(SDL_GetTicks(), g_mui.hud_until) ? (ms < 500 ? ms : 500) : ms;
}

int media_screen_wait_ms(const app_ctx_t *ctx, domain_id_t cur, int music_playing, int game) {
    int ms = wait_ms(ctx, cur, music_playing, game);
    return cur == DOMAIN_MEDIA && !media_session_browse() ? media_pad_wait_ms(ms) : ms;   /* a pressed key goes dark again */
}
