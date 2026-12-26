/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd headphone jack (docs/brick-pro-hardware.md "Headphone jack").
 * The Brick Pro codec driver (SND_SUNXI_SOC_SUN50IW10_JACK) registers an input
 * device "audiocodec sunxi Audio Jack" with SW_HEADPHONE_INSERT; there is no
 * /sys/class/switch or extcon node on this kernel. The fd is part of the main
 * loop's poll(), so a plug costs one wakeup and nothing is polled for it. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "jack.h"

#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define ROUTE_HELPER "/usr/libexec/pocketos/pocket-audio-route"
#define DEBOUNCE_MS  150

#define BITS_LONG     (sizeof(unsigned long) * 8)
#define BIT_SET(a, b) (((a)[(b) / BITS_LONG] >> ((b) % BITS_LONG)) & 1UL)

static int  g_fd = -1;
static int  g_state = -1;     /* last state read from the device */
static int  g_applied = -1;   /* state the route helper was last run for */
static long g_changed_at = 0;
static int  g_keys[JACK_KEY_COUNT];   /* headset buttons held */

static long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static int read_sw(int fd) {
    unsigned long sw[(SW_MAX + BITS_LONG) / BITS_LONG];
    memset(sw, 0, sizeof(sw));
    if (ioctl(fd, EVIOCGSW(sizeof(sw)), sw) < 0) return -1;
    return (int)BIT_SET(sw, SW_HEADPHONE_INSERT);
}

static int find_device(char *name, size_t cap) {
    for (int i = 0; i < 16; ++i) {
        char p[32];
        snprintf(p, sizeof(p), "/dev/input/event%d", i);
        int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        unsigned long bits[(SW_MAX + BITS_LONG) / BITS_LONG];
        memset(bits, 0, sizeof(bits));
        name[0] = '\0';
        ioctl(fd, EVIOCGNAME(cap), name);
        if (ioctl(fd, EVIOCGBIT(EV_SW, sizeof(bits)), bits) >= 0 &&
            BIT_SET(bits, SW_HEADPHONE_INSERT) && !strstr(name, "PocketOS")) {
            fprintf(stderr, "pocket-inputd: headphone jack: %s (%s)\n", p, name);
            return fd;
        }
        close(fd);
    }
    return -1;
}

int jack_open(void) {
    char name[96];
    g_fd = find_device(name, sizeof(name));
    if (g_fd < 0) {
        fprintf(stderr, "pocket-inputd: no SW_HEADPHONE_INSERT input device: jack routing off\n");
        return -1;
    }
    g_state = read_sw(g_fd);
    /* The boot route is applied by S15pocket-audio (pocket-audio-route auto). */
    g_applied = g_state;
    fprintf(stderr, "pocket-inputd: headphones %s at start\n", g_state == 1 ? "in" : "out");
    return g_fd;
}

int jack_state(void) { return g_state; }

void jack_read(void) {
    if (g_fd < 0) return;
    struct input_event ev[16];
    ssize_t n;
    while ((n = read(g_fd, ev, sizeof(ev))) > 0) {
        for (size_t i = 0; i < (size_t)n / sizeof(ev[0]); ++i) {
            if (ev[i].type == EV_KEY && ev[i].value != 2) {   /* headset buttons; autorepeat ignored */
                int k = ev[i].code == KEY_VOLUMEUP ? JACK_KEY_VOLUP : ev[i].code == KEY_VOLUMEDOWN ? JACK_KEY_VOLDN
                      : (ev[i].code == KEY_MEDIA || ev[i].code == KEY_PLAYPAUSE) ? JACK_KEY_MEDIA : -1;
                if (k >= 0) g_keys[k] = ev[i].value ? 1 : 0;
            } else if (ev[i].type == EV_SW && ev[i].code == SW_HEADPHONE_INSERT) {
                g_state = ev[i].value ? 1 : 0;
                g_changed_at = now_ms();
                if (!g_state) memset(g_keys, 0, sizeof(g_keys));   /* unplugged: nothing stays held */
            } else if (ev[i].type == EV_SYN && ev[i].code == SYN_DROPPED) {
                int s = read_sw(g_fd);   /* buffer overrun: re-read the real state */
                if (s >= 0) { g_state = s; g_changed_at = now_ms(); }
                memset(g_keys, 0, sizeof(g_keys));
            }
        }
    }
}

static void run_route(int headphones) {
    if (access(ROUTE_HELPER, X_OK) != 0) return;
    pid_t pid = fork();   /* SA_NOCLDWAIT (port_watchdog_init): no zombie */
    if (pid == 0) {
        if (headphones) execl(ROUTE_HELPER, ROUTE_HELPER, "headphones", (char *)NULL);
        else execl(ROUTE_HELPER, ROUTE_HELPER, "speaker", "--pause", (char *)NULL);
        _exit(127);
    }
}

int jack_key(int k) { return (k >= 0 && k < JACK_KEY_COUNT) ? g_keys[k] : 0; }

long jack_tick(void) {
    if (g_fd < 0 || g_state < 0 || g_state == g_applied) return -1;
    long left = g_changed_at + DEBOUNCE_MS - now_ms();
    if (left > 0) return left;   /* contact bounce while plugging */
    g_applied = g_state;
    fprintf(stderr, "pocket-inputd: headphones %s\n", g_state ? "plugged in" : "unplugged");
    run_route(g_state);
    return -1;
}

void jack_close(void) {
    if (g_fd >= 0) close(g_fd);
    g_fd = -1;
}

int jack_print_state(void) {
    char name[96];
    int fd = find_device(name, sizeof(name));
    if (fd < 0) return 2;
    int s = read_sw(fd);
    close(fd);
    if (s < 0) return 2;
    printf("%d\n", s);
    return 0;
}
