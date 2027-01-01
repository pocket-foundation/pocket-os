/* SPDX-License-Identifier: AGPL-3.0-only */
/* Restart / power off: show a calm "restarting…" / "powering off…" screen
 * first (dark, like the boot screen), then call the system once that frame
 * has reached the panel. Stopping services and syncing takes a few seconds;
 * without this the UI just looked frozen. */
#include "shell/shell_dots.h"
#include "core/dev_mode.h"
#include "core/draw.h"
#include "core/font.h"
#include "core/logo.h"
#include "core/sys_hw.h"
#include "core/theme.h"
#include "core/ui.h"
#include "core/idle.h"
#include "core/prefs.h"
#include "core/net_power.h"
#include "core/remote_pics.h"
#include "core/kb_form.h"
#include "domains/media/media_session.h"
#include "domains/games/game_overlay_screen.h"

#include <stdio.h>

static int g_kind;     /* SHELL_POWER_NONE / RESTART / OFF */
static int g_frames;   /* frames drawn since the request */

void shell_power_request(app_ctx_t *ctx, int kind) {
    ctx->quick_open = 0;
    shell_save_prefs(ctx);
    g_kind = kind;
    g_frames = 0;
}

int shell_power_pending(void) { return g_kind != SHELL_POWER_NONE; }

void shell_power_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = &THEMES[1];   /* always Onyx: matches the boot screen */
    draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, th->bg);
    if (ui_dots()) shell_power_dots(ctx, r, g_kind == SHELL_POWER_RESTART ? "Restarting" : "Powering off", g_kind == SHELL_POWER_RESTART ? "Saving your settings, back in a moment" : "Saving your settings");
    else {
    int lh = 150, lw = logo_width(LOGO_LOCKUP, lh);   /* dark lockup, as on the boot screen */
    logo_draw(r, LOGO_LOCKUP, 1, (SCREEN_W - lw) / 2, 236, lh, 255);
    const char *msg = g_kind == SHELL_POWER_RESTART ? "Restarting\xE2\x80\xA6" : "Powering off\xE2\x80\xA6";
    int con = ui_console(), mp = con ? ui_m()->heading_px : 26, sp = ui_value_px();
    font_draw_center(ctx->font, r, msg, SCREEN_W / 2, 440, mp, FONT_MEDIUM, th->muted);
    const char *sub = g_kind == SHELL_POWER_RESTART ? "Saving your settings, back in a moment" : "Saving your settings";
    font_draw_center(ctx->font, r, sub, SCREEN_W / 2, con ? 492 : 484, sp, FONT_REGULAR, th->muted);
    }
    /* Frame 1 is presented after this render; act on frame 2, once it is visible. */
    if (++g_frames < 2 || dev_snapshot_active()) return;   /* snapshots keep this screen for the capture */
    /* Someone chose this on the screen, so they can see it (S07pocket-rescue). */
    FILE *seen = fopen("/run/pocketos/user-off", "w");
    if (seen) fclose(seen);
    int kind = g_kind, rc = kind == SHELL_POWER_RESTART ? sys_hw_reboot() : sys_hw_poweroff();
    if (rc != 0) {   /* desktop: nothing to restart */
        g_kind = SHELL_POWER_NONE;
        shell_toast(ctx, kind == SHELL_POWER_RESTART ? "Restart (handheld only)" : "Shutdown (handheld only)", 0);
    }
}

/* ---- display off, power-key policy, sleep timer (REQ §5.4.2, §4.4) ---- */

void shell_display_off(app_ctx_t *ctx) {
    ctx->quick_open = 0;
    /* video: pause (default) or keep playing as audio only (settings > games & apps > video when the screen goes off) */
    if (media_session_video_active() && media_session_now_playing() && !prefs_get()->video_off) media_video_toggle();
    idle_force_off();   /* main_idle.c: game pause, backlight off, lock */
}

/* Suspend, only ever asked for by the user (power dialog > sleep): the
 * backlight goes off and the lock engages, one lock frame is drawn and blitted
 * (next shell_tick) and then the device suspends, so the panel holds the lock
 * screen on wake, never a split second of the app. */
static int    g_sleep_req, g_sleep_drawn;
static Uint32 g_sleep_at;

int  shell_sleep_pending(void) { return g_sleep_req; }
void shell_sleep_frame(void)   { if (g_sleep_req) g_sleep_drawn = 1; }

static void sleep_tick(app_ctx_t *ctx) {
    if (!g_sleep_req) return;
    /* Screen dark or no frame for 0.5 s (boot hand-over owns the panel): go anyway. */
    if (!g_sleep_drawn && idle_state() != IDLE_OFF && SDL_GetTicks() - g_sleep_at < 500u) return;
    g_sleep_req = g_sleep_drawn = 0;
    fprintf(stderr, "[PocketOS] sleep: lock frame shown, suspend\n");
    sys_hw_backlight_off();
    shell_save_prefs(ctx);
    shell_do_sleep(ctx);   /* pauses media, suspends; the lock screen is up on wake */
}

void shell_sleep_request(app_ctx_t *ctx) {
    if (g_sleep_req) return;
    if (!lock_active()) lock_engage(ctx);
    sys_hw_backlight_off();
    g_sleep_req = 1; g_sleep_drawn = 0; g_sleep_at = SDL_GetTicks();
}

void shell_power_key(app_ctx_t *ctx) {
    if (pmenu_open()) { pmenu_close(); return; }   /* power dialog open: a press is cancel, never sleep */
    if (g_sleep_req) return;
    ctx->quick_open = 0;
    switcher_close();
    if (!lock_active()) lock_engage(ctx);   /* pauses a running game */
    /* Like a phone (user decision 2026-12-12): power only locks and turns the screen off.
     * It never suspends by itself (user decision 2026-12-26): sleep is a key of the power dialog. */
    shell_display_off(ctx);
}

void shell_screen_went_off(app_ctx_t *ctx) {
    if (prefs_get()->lock_on_wake && !lock_active()) lock_engage(ctx);
}

static const int k_timer_min[] = {0, 15, 30, 60, 90};
#define TIMER_N ((int)(sizeof(k_timer_min) / sizeof(k_timer_min[0])))
static int    g_timer_idx;
static Uint32 g_timer_end;

/* No toast: the Control Center tile shows the time left (a toast covered the wayfinding). */
void sleep_timer_cycle(app_ctx_t *ctx) {
    (void)ctx;
    g_timer_idx = (g_timer_idx + 1) % TIMER_N;
    g_timer_end = SDL_GetTicks() + (Uint32)k_timer_min[g_timer_idx] * 60000u;
}

int sleep_timer_left_s(void) {
    if (!g_timer_idx) return -1;
    Sint32 left = (Sint32)(g_timer_end - SDL_GetTicks());
    return left > 0 ? (int)((left + 999) / 1000) : 0;
}

void sleep_timer_label(char *out, size_t cap) {
    int s = sleep_timer_left_s();
    if (s < 0) snprintf(out, cap, "Off");
    else if (s < 60) snprintf(out, cap, "%d s left", s);
    else snprintf(out, cap, "%d min left", (s + 59) / 60);
}

void shell_tick(app_ctx_t *ctx) {
    if (!ctx) return;
    shot_tick(ctx);
    /* Server pictures belong to the viewer: leaving Photos any way (HOME, the
     * switcher, a hand-off) ends the session and deletes the cached copies. */
    if (rp_active() && ctx->current != DOMAIN_PHOTOS) rp_close();
    lock_frame(ctx);
    sleep_tick(ctx);      /* power dialog > sleep: suspend once the lock frame is on the panel */
    keys_tick(ctx);       /* HOME hold timing + side switch (shell_keys.c) */
    shell_art_tick(ctx);   /* game art job: pipe, pause / resume rules, toasts (shell_art.c) */
    media_session_set_hold(game_overlay_running());   /* mixed queue: no video during a game */
    const char *mt = media_session_take_toast();
    if (mt) shell_toast(ctx, mt, 1);   /* media only posts failures ("can't play this video", no music service) */
    if (g_timer_idx && sleep_timer_left_s() == 0) {   /* expired: media stops, screen off and locked; no suspend */
        g_timer_idx = 0;
        fprintf(stderr, "[PocketOS] sleep timer: media paused, screen off\n");
        if (media_session_video_active() && media_session_now_playing()) media_video_toggle();
        if (media_session_status()->playing) media_session_cmd("PAUSE");
        shell_display_off(ctx);
    }
}

void shell_incognito_toggle(app_ctx_t *ctx) {
    sys_prefs_t p = *prefs_get();
    p.incognito = !p.incognito;
    sys_hw_prefs_save(&p);
    (void)ctx;   /* no toast: the Control Center tile says "no history" / "off" */
}

void shell_incognito_after_wake(app_ctx_t *ctx) {
    if (!prefs_get()->incognito) return;
    if (game_overlay_running()) game_overlay_quit(ctx);
    if (media_session_has_video() || media_session_video_active()) media_stop_active();   /* video first */
    if (media_session_has_track()) media_session_cmd("STOP");
    shell_goto(ctx, DOMAIN_HOME);
    sys_prefs_t p = *prefs_get();
    p.incognito = 0;
    sys_hw_prefs_save(&p);
    shell_toast(ctx, "Incognito ended", 0);
}
