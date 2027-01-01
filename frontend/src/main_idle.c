/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L   /* sigaction */
#include "main_idle.h"
#include "main_wait.h"
#include "main_screen.h"
#include "platform/fbdev.h"
#include <signal.h>
#include "core/dev_mode.h"
#include "core/hold.h"
#include "core/idle.h"
#include "core/leds.h"
#include "core/net_power.h"
#include "core/prefs.h"
#include "core/sys_amp.h"
#include "core/sys_hw.h"
#include "core/wallpaper.h"
#include "core/webd_client.h"
#include "shell/shell.h"
#include "domains/ebook/ebook_screen.h"
#include "domains/files/files_screen.h"
#include "domains/games/achv_off.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/games/games_pm_install.h"
#include "domains/games/retroarch.h"
#include "core/art_job.h"
#include "domains/media/media_session.h"
#include "domains/photos/photos_screen.h"
#include "domains/settings/settings_screen.h"
#include "domains/settings/settings_ctrl.h"

#include <stdio.h>
#include <unistd.h>

static int g_handheld;
static int g_applied = 100;        /* backlight level last written */
static int g_dark_frame;           /* one render in the dark: the lock screen into the framebuffer */
static int g_blocked, g_long;
static int g_batt_pending = -1;    /* pct of a warning that fired while off */
static int g_was_grace;
static idle_state_t g_last_st = IDLE_ON;   /* last frame's state: display off can flip it between frames */
static int g_blanked;              /* fb0 blanked: no scanout while the screen is off */
/* LCD output (display engine + panel) switched off once the screen has been
 * off this long: its 60 Hz vsync irq keeps the CPUs out of cluster sleep, but
 * switching it back costs ~0.9 s of panel init on wake, so a quick re-wake
 * (timeout just hit, power key tap, changing the song) stays instant. Two minutes
 * by user wish: waking must feel like a phone. */
#define DE_OFF_MS 120000u
static int g_de_off;               /* sys_hw_display_engine(0) was called */
static Uint32 g_off_at;            /* SDL ticks at the screen-off edge */

static unsigned clock_ms(void) { return SDL_GetTicks(); }

/* pocket-inputd watches these (run_watch.c): no stick reads while the screen is
 * off, quicker idle stick polling while a game plays. Edge-driven, handheld only. */
static int g_flag_off = -1, g_flag_game = -1;
static void run_flag(int *cur, int on, const char *name) {
    if (!g_handheld || on == *cur) return;
    char p[64];
    snprintf(p, sizeof(p), "/run/pocketos/%s", name);
    if (on) { FILE *f = fopen(p, "w"); if (f) fclose(f); }
    else unlink(p);
    *cur = on;
}

/* A new system on trial counts as good once this loop has turned for 20 s and the
 * buttons are open and the screen shows a picture: else nobody could go back by hand
 * (S99zpocket-bootok): the file holds our pid, so an older run cannot vouch for us. */
static void report_ready(void) {
    static int done;
    if (done || !g_handheld || !main_screen_ok(main_idle_off()) || SDL_GetTicks() < 20000u || !main_wait_pad_ok()) return;
    done = 1;
    FILE *f = fopen("/run/pocketos/ui-ready", "w");
    if (f) { fprintf(f, "%d\n", (int)getpid()); fclose(f); }
}

/* A write to a closed pipe/socket (musicd or webd restarting, a helper that
 * exited early) must fail with EPIPE, not kill the UI back to home (exit 141).
 * A no-op handler, not SIG_IGN: handlers reset on exec, so games and ports
 * still get the default SIGPIPE behaviour. */
static void on_sigpipe(int sig) { (void)sig; }

int main_idle_edge_pending(void) { return main_idle_off() != (g_last_st == IDLE_OFF); }

void main_idle_init(void) {
    if (!dev_snapshot_active()) {   /* a restart while the screen was off left fb0 blanked / the LCD output off */
        sys_hw_display_engine(1);
        sys_hw_display_blank(0);
        sys_amp_recover();
    }
    struct sigaction sa = {0};
    sa.sa_handler = on_sigpipe;
    sa.sa_flags = SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGPIPE, &sa, NULL);
    idle_set_clock(clock_ms);
    idle_init(dev_snapshot_active() ? 0 : prefs_get()->screen_off_s);   /* snapshots never dim */
    sys_hw_set_cpu_profile(prefs_get()->cpu_profile);                    /* settings > battery & sleep > speed */
}

void main_idle_dispatch(app_ctx_t *shell, input_action_t act) {
    if (shell_buttons_locked()) {   /* side switch lock: no wake; the shell only toasts while lit */
        if (idle_state() == IDLE_ON) shell_dispatch(shell, act);
        return;
    }
    if ((act == ACT_VOL_UP || act == ACT_VOL_DOWN || act == ACT_PLAY_PAUSE) && idle_state() == IDLE_OFF) {
        idle_poke();               /* volume / media keys work, the screen stays off (§4, REQ §17.7) */
        shell_dispatch(shell, act);
        return;
    }
    if (idle_input()) return;      /* the press that brings the light back does nothing else */
    shell_dispatch(shell, act);
}

int  main_idle_press(void)   { return idle_input(); }
void main_idle_release(void) { idle_input_up(); hold_note_release(); }
int  main_idle_off(void)     { return idle_state() == IDLE_OFF; }
int  main_idle_animating(void) { return idle_animating(); }

/* Edge-driven so every counter stays balanced whatever screen is on top. */
static void hold(int *held, int want, void (*fn)(int)) {
    want = want ? 1 : 0;
    if (want != *held) { fn(want ? +1 : -1); *held = want; }
}

int main_idle_frame(app_ctx_t *shell, int handheld) {
    g_handheld = handheld;
    report_ready();
    int grace = sys_hw_power_key_blocked();   /* just resumed from a suspend (power dialog > sleep) */
    if (grace && !g_was_grace) {   /* resume unblanked it and switched the LCD output back on (sys_hw_sleep) */
        idle_resume(); g_applied = 100; g_blanked = 0; g_de_off = 0;
        sys_hw_battery_slow(0);
    }
    g_was_grace = grace;

    domain_id_t cur = shell_current(shell);
    hold(&g_blocked, (media_session_video_active() && media_session_now_playing()) ||
                     (cur == DOMAIN_PHOTOS && photos_slideshow_running()) ||
                     settings_sys_busy(), idle_inhibit);   /* update / backup running: stay on */
    hold(&g_long, game_overlay_playing() || (cur == DOMAIN_EBOOK && ebook_reading()) ||
                  (cur == DOMAIN_FILES && files_pairing_visible()), idle_relax);
    idle_state_t before = g_last_st;

    shell_tick(shell);   /* sleep timer, lock screen, screenshot results (screen on or off) */
    files_transfer_tick(shell, cur == DOMAIN_FILES);   /* finish toast, results, conflict notice */
    idle_state_t st = idle_tick(SDL_GetTicks());
    g_last_st = st;
    run_flag(&g_flag_off, st == IDLE_OFF, "screen-off");
    sys_amp_rest(st == IDLE_OFF && !media_session_now_playing());   /* silent in the dark: speaker amplifier off */
    /* wi-fi power save + companion device state (core/net_power.h); network jobs keep the radio awake */
    settings_update_auto(shell, st == IDLE_OFF, game_overlay_playing());   /* automatic updates: due at most once a day */
    net_power_frame(st == IDLE_OFF, settings_sys_busy() || settings_update_background() || art_job_running() ||
                                    pm_install_running() || files_transfer_busy() || achv_off_running());
    int bad;
    const char *say = achv_off_tick(retroarch_active(), &bad);   /* achievements for offline: the end of the job */
    if (say) shell_toast(shell, say, bad);
    run_flag(&g_flag_game, game_overlay_playing(), "game-active");
    sys_hw_battery_worker(game_overlay_playing());
    settings_ctrl_tick(shell, st != IDLE_OFF && shell_current(shell) == DOMAIN_SETTINGS && !lock_active() && !shell_overlay_modal(shell));
    leds_frame(st == IDLE_OFF);   /* lights when screen off, low battery lights (edges only) */
    if (st == IDLE_OFF && before != IDLE_OFF) {
        game_overlay_pause();      /* a running game is paused before the light goes */
        if (handheld) sys_hw_backlight_off();
        g_applied = 0;
        g_off_at = SDL_GetTicks();
        sys_hw_battery_slow(1);   /* fewer AXP2202 reads while dark */
        sys_hw_cpu_screen_off(1); /* hold CPU at min freq while dark */
        shell_screen_went_off(shell);   /* lock screen on wake (prefs lock_on_wake) */
        g_dark_frame = lock_active();   /* draw the lock once while dark: a wake or resume never shows the app */
        fprintf(stderr, "[PocketOS] screen off (%s)\n", idle_forced() ? "display off" : "idle");
    }
    if (st != IDLE_OFF && before == IDLE_OFF) {
        sys_hw_battery_slow(0); sys_hw_cpu_screen_off(0);
        if (!game_overlay_playing()) wall_day_check();   /* the daily wallpaper, before the wake frame */
    }
    if (st != IDLE_OFF && before == IDLE_OFF && g_blanked) {   /* scanout back before the wake frame is drawn */
        if (g_de_off) { sys_hw_display_engine(1); g_de_off = 0; }   /* ~0.9 s panel init, backlight still 0 */
        sys_hw_display_blank(0);
        sys_hw_backlight_off();   /* unblank may relight the panel: dark until the frame is up */
        g_blanked = 0;
    }
    if (st != IDLE_OFF && before == IDLE_OFF && g_batt_pending >= 0) {
        char msg[48];
        snprintf(msg, sizeof(msg), "Battery low \xC2\xB7 %d%%", g_batt_pending);
        shell_toast(shell, msg, 1);
        g_batt_pending = -1;
    }
    if (st == IDLE_OFF && g_dark_frame) { g_dark_frame = 0; return 0; }   /* backlight stays off (main_idle_backlight) */
    return st == IDLE_OFF;
}

void main_idle_overlay(SDL_Renderer *r) {
    if (g_handheld) return;
    int a = 255 - idle_level() * 255 / 100;
    if (a <= 0) return;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, (Uint8)a);
    SDL_RenderFillRect(r, NULL);
}

void main_idle_backlight(void) {
    if (!g_handheld) return;
    if (idle_state() == IDLE_OFF) {   /* after the dark lock frame's blit: nothing is drawn while blanked */
        if (!g_blanked) { fbdev_flush(); sys_hw_display_blank(1); g_blanked = 1; }
        else if (!g_de_off && SDL_GetTicks() - g_off_at >= DE_OFF_MS) { sys_hw_display_engine(0); g_de_off = 1; }
        return;
    }
    int lv = idle_level();
    if (lv == g_applied) return;
    if (g_applied <= 0) fbdev_flush();   /* lighting up from dark: the new frame must be on the panel first */
    if (lv >= 100) sys_hw_backlight_on();
    else sys_hw_backlight_level(lv);
    g_applied = lv;
}

int main_idle_defer_battery(void) {
    if (idle_state() != IDLE_OFF) return 0;
    int pct = -1, chg = 0;
    sys_hw_get_battery(&pct, &chg);
    g_batt_pending = pct >= 0 ? pct : 0;
    return 1;
}
