/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L   /* O_CLOEXEC under -std=c11 */
#include "main_wait.h"
#include "main_idle.h"
#include "main_input.h"
#include "main_jack.h"
#include "main_power.h"
#include "main_repeat.h"
#include "core/clock.h"
#include "core/art_job.h"
#include "core/audio_out.h"
#include "core/motion.h"
#include "core/prefs.h"
#include "core/recents.h"
#include "core/sys_hw.h"
#include "core/wake.h"
#include "core/pad_test.h"
#include "shell/shell.h"
#include "shell/boot_handover.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/media/media_screen.h"
#include "domains/media/media_session.h"
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_usb.h"
#include "domains/settings/settings_screen.h"

#include <fcntl.h>
#include <poll.h>
#ifdef __linux__
#include <linux/input.h>
#include <sys/ioctl.h>
#endif
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SKIP_MAX_MS 10000u   /* PF-7 safety net: a full frame at least this often */

static int    g_pad = -2;     /* -2 not looked for yet, -1 not found */
static Uint32 g_pad_retry;

/* A second fd on the pocket-inputd pad: only a doorbell, SDL reads its own. */
static int open_pad(void) {
#ifndef __linux__
    return -1;
#else
    for (int i = 0; i < 16; ++i) {
        char p[32], name[96] = "";
        snprintf(p, sizeof(p), "/dev/input/event%d", i);
        int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) >= 0 && strstr(name, "PocketOS-Gamepad")) {
            fprintf(stderr, "[PocketOS] idle wait: pad %s\n", p);
            return fd;
        }
        close(fd);
    }
    return -1;
#endif
}

static int pad_fd(void) {
    if (g_pad >= 0) return g_pad;
    if (!sys_hw_is_handheld()) return -1;
    Uint32 now = SDL_GetTicks();
    if (g_pad == -1 && now - g_pad_retry < 5000u) return -1;   /* pocket-inputd not up yet */
    g_pad_retry = now;
    g_pad = open_pad();
    if (g_pad < 0) g_pad = -1;
    wake_init();
    return g_pad;
}

int main_wait_pad_ok(void) { return pad_fd() >= 0; }

static void drain(int fd) {
    char buf[24 * 16];
    while (read(fd, buf, sizeof(buf)) > 0) {}
}

/* poll() on input + wake; 1 = woken, 0 = timed out. with_wake = 0: worker
 * news does not wake (screen off: mpv frames, covers wait for the light). */
static int sleep_poll(int timeout_ms, int pwr_fd, int with_wake) {
    struct pollfd p[5];
    int n = 0, pad = pad_fd(), jack = main_jack_fd();
    p[n++] = (struct pollfd){pad, POLLIN, 0};
    if (pwr_fd >= 0) p[n++] = (struct pollfd){pwr_fd, POLLIN, 0};
    if (jack >= 0) p[n++] = (struct pollfd){jack, POLLIN, 0};
    if (pad_test_fd() >= 0) p[n++] = (struct pollfd){pad_test_fd(), POLLIN, 0};   /* "Check the controls" */
    if (with_wake && wake_fd() >= 0) p[n++] = (struct pollfd){wake_fd(), POLLIN, 0};
    int rc = poll(p, (nfds_t)n, timeout_ms);
    if (rc <= 0) return 0;
    if (p[0].revents & (POLLERR | POLLHUP | POLLNVAL)) { close(g_pad); g_pad = -1; g_pad_retry = 0; }   /* pad went away */
    else if (p[0].revents & POLLIN) drain(pad);
    if (with_wake) wake_drain();
    return 1;   /* power key / jack: their own pollers read them this pass */
}

static int busy_now(app_ctx_t *shell, int bg_job, Uint32 last_input) {
    return main_idle_animating() || motion_active() || settings_ctrl_frame_ms() == 16 || SDL_GetTicks() - last_input < 2500 || media_session_video_busy() ||
           game_overlay_playing() || bg_job || shell_overlay_modal(shell) || shell_hud_wait_ms(shell) == 0 ||
           settings_net_animating() || settings_usb_animating() || settings_controls_animating() || repeat_active() || main_input_stick_busy() ||
           boot_handover_active() || (shell_current(shell) == DOMAIN_MEDIA && media_screen_viz_visible(shell));
}

static int cap(int ms, int c) { return (c > 0 && c < ms) ? c : ms; }   /* c <= 0: no limit */

int main_wait(app_ctx_t *shell, int pwr_fd, int bg_job, Uint32 last_input, SDL_Event *ev, int *have) {
    *have = 0;
    int off = main_idle_off(), ms;
    if (main_idle_edge_pending()) return 1;   /* display off / on just flipped: apply it before sleeping */
    if (off) {   /* screen off: no render; volume / media keys and the power key still wake it */
        int on = media_session_now_playing();   /* a paused video needs no ticks */
        ms = bg_job || (on && media_session_video_active()) ? 100 : on ? 1500 : 2000;
        if (repeat_active()) ms = cap(ms, 40);                 /* held volume keeps stepping in the dark */
        if (sys_hw_power_key_blocked()) ms = cap(ms, 100);     /* just resumed: catch the wake-grace edge */
    } else {
        if (busy_now(shell, bg_job, last_input)) return 1;
        const music_status_t *mst = media_session_status();
        ms = media_screen_wait_ms(shell, shell_current(shell), mst && mst->playing && !lock_active(), game_overlay_running());
        ms = cap(ms, shell_hud_wait_ms(shell) + 1);   /* a static toast: wake for its fade-out */
        ms = cap(ms, settings_ctrl_frame_ms());
    }
    int pw = main_power_wait_ms();   /* power key held: the long press fires on time */
    if (pw >= 0 && pw < ms) ms = pw;
    /* Screen off: queued worker events (mpv frames with "keep audio") wait for the light. */
    if (!off && SDL_HasEvents(SDL_FIRSTEVENT, SDL_LASTEVENT)) return 1;
    if (pad_fd() >= 0) return sleep_poll(ms, pwr_fd, !off);
    if (off) { SDL_Delay(ms < 100 ? (Uint32)ms : 100u); return 1; }   /* fallback: ~10 Hz tick as before */
    *have = SDL_WaitEventTimeout(ev, ms);
    return 1;
}

int main_wait_frame_ms(void) {
    int f = settings_ctrl_frame_ms() > media_viz_frame_ms() ? settings_ctrl_frame_ms() : media_viz_frame_ms();
    return f > 16 ? f : 16;
}

/* Everything a still Home frame shows that can change without input. */
static unsigned fingerprint(app_ctx_t *shell) {
    unsigned h = 2166136261u;
#define MIX(v) (h = (h ^ (unsigned)(v)) * 16777619u)
    int batt = -1, chg = 0;
    sys_hw_get_battery(&batt, &chg);
    MIX(time(NULL) / 60); MIX(batt); MIX(chg); MIX(settings_net_bar_level()); MIX(settings_usb_state_code()); MIX(audio_out_bt());
    MIX(prefs_get()->time_24h); MIX(recents_rev()); MIX(shell_current(shell)); MIX(clock_valid());
    MIX(shell_overlay_visible(shell)); MIX(lock_active());   /* a toast / OSD just ended: draw it away */
    const music_status_t *ms = media_session_status();
    if (ms) {
        MIX(ms->playing); MIX(ms->index); MIX(ms->pos_sec); MIX(ms->dur_sec); MIX(ms->gen); MIX(ms->out * 4 + ms->out_err);
        for (const char *p = ms->title; *p; ++p) MIX(*p);
    }
    MIX(media_prefs_get()->video_playing); MIX(media_prefs_get()->video_pos_sec);
#undef MIX
    return h;
}

int main_wait_skip(app_ctx_t *shell, int woke, int dark) {
    static unsigned last;
    static int have_last;
    static Uint32 full_at;
    if (dark || game_overlay_playing()) { have_last = 0; return 0; }
    unsigned fp = fingerprint(shell);
    Uint32 now = SDL_GetTicks();
    int same = have_last && fp == last;
    last = fp;
    have_last = 1;
    int part;   /* drawn in part last time: once whole before it rests */
    /* Only Home with nothing on top is known to be still between status changes;
     * the lock screen skips its own unchanged frames (lock_frame_same). */
    int ok = !woke && same && shell_current(shell) == DOMAIN_HOME && !lock_active() && !shell_overlay_visible(shell) &&
             shell_frame_damage(&part) == NULL && !art_job_running() && !boot_handover_active() && now - full_at < SKIP_MAX_MS;
    if (!ok) full_at = now;
    return ok;
}
