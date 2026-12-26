/* SPDX-License-Identifier: AGPL-3.0-only */
#include "main_power.h"
#include "main_idle.h"
#include "core/kb.h"
#include "core/sys_hw.h"
#include "shell/shell.h"
#include "domains/media/media_session.h"

#include <SDL.h>
#include <fcntl.h>
#ifdef __linux__
#include <linux/input.h>
#endif
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define LONG_MS 1200u

static Uint32 g_down_ms;
static int    g_long_fired;

int main_power_open(void) {
#ifndef __linux__
    return -1;   /* desktop preview (macOS): no evdev */
#else
    for (int i = 0; i < 8; ++i) {
        char p[32];
        snprintf(p, sizeof(p), "/dev/input/event%d", i);
        int fd = open(p, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        unsigned char bits[(KEY_MAX + 7) / 8];
        memset(bits, 0, sizeof(bits));
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) >= 0 &&
            (bits[KEY_POWER / 8] & (1u << (KEY_POWER % 8)))) {
            fprintf(stderr, "[PocketOS] power key: %s\n", p);
            return fd;
        }
        close(fd);
    }
    return -1;
#endif
}

void main_power_poll(int fd, app_ctx_t *shell) {
    static int woke = 0;   /* this press turned the screen back on: its release must not suspend */
    if (fd < 0) return;
#ifdef __linux__
    struct input_event ie;
    while (read(fd, &ie, sizeof(ie)) == (ssize_t)sizeof(ie)) {
        /* Post-resume grace: drop the wake press/release and forget any half press. */
        if (sys_hw_power_key_blocked()) { g_down_ms = 0; g_long_fired = 0; continue; }
        if (ie.type == EV_KEY && ie.code == KEY_POWER) {
            if (ie.value == 1) { g_down_ms = SDL_GetTicks(); g_long_fired = 0; woke = main_idle_press(); }
            else if (ie.value == 0 && g_down_ms) {
                if (!g_long_fired && !woke) shell_dispatch(shell, ACT_SLEEP);
                g_down_ms = 0; g_long_fired = 0; woke = 0;
                main_idle_release();
            }
        }
    }
#else
    (void)woke;
#endif
    if (g_down_ms && !g_long_fired && (SDL_GetTicks() - g_down_ms) >= LONG_MS) {
        g_long_fired = 1;
        shell_dispatch(shell, ACT_POWER_LONG);   /* power dialog, while still held */
    }
}

int main_power_wait_ms(void) {
    if (!g_down_ms || g_long_fired) return -1;
    Uint32 held = SDL_GetTicks() - g_down_ms;
    return held >= LONG_MS ? 0 : (int)(LONG_MS - held);
}

/* Low-battery toasts and the clean auto-shutdown (no-op off-device). */
void main_power_battery(app_ctx_t *shell) {
    static Uint32 halt_at;
    char msg[128];
    int ev = sys_hw_battery_event(msg, sizeof(msg));
    if (ev != SYS_BATT_NONE) {
        kb_sentence(msg, sizeof(msg), msg);
        if (ev != SYS_BATT_WARN || !main_idle_defer_battery()) shell_toast(shell, msg, 1);   /* off: shown on wake */
    }
    if (ev == SYS_BATT_CRITICAL && !halt_at) {
        media_session_cmd("PAUSE");
        halt_at = SDL_GetTicks() + 3000u; /* let the toast render first */
    }
    if (halt_at && SDL_GetTicks() >= halt_at) {
        halt_at = 0;
        sys_hw_poweroff();
    }
}
