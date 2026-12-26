/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L   /* O_CLOEXEC under -std=c11 (AArch64 cross-build) */
#include "main_jack.h"
#include "main_btaudio.h"
#include "main_idle.h"
#include "core/sys_hw.h"
#include "shell/shell.h"
#include "domains/media/media_session.h"

#include <fcntl.h>
#ifdef __linux__
#include <linux/input.h>
#endif
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define BITS_LONG     (sizeof(unsigned long) * 8)
#define BIT_SET(a, b) (((a)[(b) / BITS_LONG] >> ((b) % BITS_LONG)) & 1UL)

static int g_fd = -2;     /* -2 not opened yet, -1 no jack device */
static int g_last = -1;   /* last state acted on */

static int open_jack(void) {
#ifndef __linux__
    return -1;   /* desktop preview (macOS): no evdev */
#else
    for (int i = 0; i < 16; ++i) {
        char p[32], name[96] = "";
        snprintf(p, sizeof(p), "/dev/input/event%d", i);
        int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        unsigned long bits[(SW_MAX + BITS_LONG) / BITS_LONG];
        memset(bits, 0, sizeof(bits));
        ioctl(fd, EVIOCGNAME(sizeof(name)), name);
        if (ioctl(fd, EVIOCGBIT(EV_SW, sizeof(bits)), bits) >= 0 &&
            BIT_SET(bits, SW_HEADPHONE_INSERT) && !strstr(name, "PocketOS")) {
            unsigned long sw[(SW_MAX + BITS_LONG) / BITS_LONG];
            memset(sw, 0, sizeof(sw));
            if (ioctl(fd, EVIOCGSW(sizeof(sw)), sw) >= 0) g_last = (int)BIT_SET(sw, SW_HEADPHONE_INSERT);
            fprintf(stderr, "[PocketOS] headphone jack: %s (%s), headphones %s\n", p, name, g_last == 1 ? "in" : "out");
            return fd;
        }
        close(fd);
    }
    return -1;
#endif
}

static void on_change(app_ctx_t *shell, int in) {
    int was_playing = media_session_now_playing() && !media_remote_on();
    if (!in) {
        /* Unplugged: never carry on through the speaker. Music is also paused by
         * pocket-audio-route; HUSH is idempotent (and leaves a browser playing) and resyncs the session. */
        if (media_prefs_get()->video_playing) media_video_toggle();
        media_session_cmd("HUSH");
    }
    if (main_idle_off()) return;   /* screen off: route only, no toast (screen-timeout.md) */
    shell_toast(shell, in ? "Headphones connected"
                          : was_playing ? "Headphones unplugged, paused" : "Speaker on", 0);
}

int main_jack_fd(void) { return g_fd; }

void main_jack_poll(app_ctx_t *shell) {
    main_btaudio_poll(shell);   /* bluetooth audio route change (docs/bluetooth-audio.md) */
    if (g_fd == -2) g_fd = sys_hw_is_handheld() ? open_jack() : -1;
    if (g_fd < 0) return;
#ifdef __linux__
    struct input_event ev[8];
    ssize_t n;
    int state = -1;
    while ((n = read(g_fd, ev, sizeof(ev))) > 0)
        for (size_t i = 0; i < (size_t)n / sizeof(ev[0]); ++i)
            if (ev[i].type == EV_SW && ev[i].code == SW_HEADPHONE_INSERT) state = ev[i].value ? 1 : 0;
    if (state < 0 || state == g_last) return;   /* only the settled state of this pass */
    g_last = state;
    on_change(shell, state);
#else
    (void)on_change; (void)g_last;
#endif
}
