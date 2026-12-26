/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Wi-Fi power save policy + device power notices for the Web Companion.
 * Contract in core/net_power.h. Edge-driven: nothing here wakes the loop.
 * /proc/net/tcp is read once per screen-off edge, then every 30 s only while
 * an ssh session holds power save off or the screen is on. */
#include "core/net_power.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/sys_hw.h"
#include "core/webd_client.h"

#include <SDL.h>

#include <stdio.h>
#include <string.h>

static int  g_off;          /* screen off last frame */
static int  g_ssh;          /* an ssh session was open at the last screen-off edge */
static int  g_ps = -1;      /* last applied power save: -1 = unknown (apply next frame) */
static int  g_dev = -1;     /* last DEVICE state told to webd: 0 awake, 1 screen off, 2 + power save */

/* Established TCP connection on local port 22 (dropbear session). */
static int ssh_in(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[256];
    int found = 0;
    if (!fgets(line, sizeof line, f)) { fclose(f); return 0; }   /* header */
    while (!found && fgets(line, sizeof line, f)) {
        char local[64], st[8];
        unsigned slot;
        if (sscanf(line, " %u: %63s %*s %7s", &slot, local, st) != 3) continue;
        const char *port = strrchr(local, ':');
        found = port && !strcmp(port, ":0016") && !strcmp(st, "01");
    }
    fclose(f);
    return found;
}
static int ssh_session(void) { return ssh_in("/proc/net/tcp") || ssh_in("/proc/net/tcp6"); }

void net_power_frame(int screen_off, int jobs_busy) {
    if (dev_snapshot_active()) return;
    Uint32 now = SDL_GetTicks();
    /* ssh: looked at on every screen edge, then every 30 s while a session
     * holds power save off (screen off) or the screen is on. */
    static Uint32 ssh_at;
    int edge = screen_off != g_off;
    if (edge || ((g_ssh || !screen_off) && now - ssh_at >= 30000u)) { g_ssh = ssh_session(); ssh_at = now; }
    g_off = screen_off;
    int active = g_ssh || jobs_busy || webd_busy();
    /* Screen off and idle only. Never with the screen on (D24 reverted 2026-12-18):
     * the XR829's beacon-loss drops were reported while it dozed with the screen
     * on (docs/wifi-diagnostics.md §3). */
    int want = prefs_get()->wifi_ps && !active && screen_off;
    if (want != g_ps) {
        sys_hw_wifi_powersave(want);
        if (g_ps >= 0 || want) fprintf(stderr, "[PocketOS] wi-fi power save %s\n", want ? "on" : "off");
        g_ps = want;
    }
    int dev = screen_off ? (want ? 2 : 1) : 0;
    if (dev != g_dev) {
        static const char *const cmd[] = {"DEVICE awake", "DEVICE screen_off ps=0", "DEVICE screen_off ps=1"};
        if (webd_command(cmd[dev]) == 0) g_dev = dev;   /* queue full: retry next frame */
    }
}

void net_power_before_sleep(void) {
    g_ps = -1;
    g_dev = -1;
    if (dev_snapshot_active() || !sys_hw_is_handheld()) return;
    webd_status_t ws;
    webd_get(&ws);
    if (!ws.reachable || !ws.enabled) return;
    if (webd_command_sync("SLEEPING user", 1200) != 0) fprintf(stderr, "[PocketOS] companion did not confirm the sleep notice\n");
}
