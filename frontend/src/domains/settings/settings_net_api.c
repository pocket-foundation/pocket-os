/* SPDX-License-Identifier: AGPL-3.0-only */
/* Network settings: polling, global toasts and the public seam (settings_net.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_net_priv.h"
#include "domains/settings/settings_ctrl.h"
#include "core/kb.h"
#include "core/sys_hw.h"
#include "core/webd_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#define ELLIPSIS "\xE2\x80\xA6"
#define DOT " \xC2\xB7 "

/* "connecting" + 1..3 cycling dots: a live state that costs one short string. */
static const char *anim(const char *base) {
    static char buf[4][40];
    static int k;
    char *b = buf[k = (k + 1) & 3];
    int n = 1 + (int)((SDL_GetTicks() / 350u) % 3u);
    snprintf(b, sizeof(buf[0]), "%s%.*s", base, n, "...");
    return b;
}

static Uint32 g_quiet_until;
void net_quiet(void) { g_quiet_until = SDL_GetTicks() + 10000u; }
int  net_quiet_now(void) { return (Sint32)(g_quiet_until - SDL_GetTicks()) > 0; }

static void spawn1(net_job_t j, const char *cmd) {
    const char *argv[] = {cmd, NULL};
    net_spawn(j, argv, NULL, NULL);
}

void settings_net_refresh_async(void) { spawn1(J_STATUS, "wifi-status"); spawn1(J_BT_STATUS, "bt-status"); }

static int wifi_ui_open(void) {
    return g_net_panel == NP_WIFI || g_net_panel == NP_OSK || g_net_panel == NP_SHEET || g_net_panel == NP_FORGET;
}

static int companion_on(void) {
    webd_status_t w;
    webd_get(&w);
    return w.reachable && w.enabled;
}

/* §8.3: toasts that can appear on any screen. A drop nobody asked for says
 * that it is being fixed, and its end; a drop that stays says so only when
 * ssh or the companion depended on it. */
static void global_toasts(app_ctx_t *ctx) {
    static int prev_conn = -1, pw_told, drop_told;
    const wifi_status_t *w = net_wifi();
    if (!w->known) return;
    int conn = (w->state == WS_CONNECTED);
    if (!w->enabled) drop_told = 0;
    if (prev_conn == 1 && !conn && w->state != WS_CONNECTING && !net_quiet_now() && !net_busy(J_CONNECT)) {
        if (w->state == WS_RECONNECTING) { shell_toast(ctx, "Wi-Fi dropped" DOT "reconnecting" ELLIPSIS, 0); drop_told = 1; }
        else if (settings_net_ssh_enabled() || companion_on()) shell_toast(ctx, "Wi-Fi disconnected", 1);
    }
    if (conn && prev_conn == 0 && drop_told) { shell_toast(ctx, "Wi-Fi back", 0); drop_told = 0; }
    if (w->state != WS_CONNECTING) prev_conn = conn;
    if (!pw_told && w->state == WS_FAILED && w->saved && !strcmp(w->reason, "wrong_password")
        && !net_busy(J_CONNECT) && !net_quiet_now()) {
        char msg[96];
        snprintf(msg, sizeof(msg), "\"%.40s\" needs its password again", w->ssid);
        shell_toast(ctx, msg, 1);
        pw_told = 1;   /* once per boot */
    }
}

/* Top-bar bars between full status reads, in-process (no pocket-net spawn).
 * First wpa_supplicant's control socket (the path pocket-net gives it):
 * SIGNAL_POLL over a UNIX datagram socket bound under /tmp, short timeout.
 * Same reading as `wpa_cli signal_poll`; no scan, safe while associated.
 * 0 = unavailable (no socket, not associated, no answer). */
#define WPA_CTRL_SOCK "/var/run/wpa_supplicant/wlan0"
static int g_poll_dbm;
static int ctrl_dbm(void) {
    int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd < 0) return 0;
    struct sockaddr_un me, wpa;
    memset(&me, 0, sizeof me);
    memset(&wpa, 0, sizeof wpa);
    me.sun_family = wpa.sun_family = AF_UNIX;
    snprintf(me.sun_path, sizeof me.sun_path, "/tmp/pocketos-ui-wpa-%d", (int)getpid());
    snprintf(wpa.sun_path, sizeof wpa.sun_path, "%s", WPA_CTRL_SOCK);
    unlink(me.sun_path);   /* a leftover from a crashed run with the same pid */
    int dbm = 0;
    if (bind(fd, (struct sockaddr *)&me, sizeof me) == 0) {
        struct timeval tv = {0, 200000};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        char buf[512];
        if (connect(fd, (struct sockaddr *)&wpa, sizeof wpa) == 0 && send(fd, "SIGNAL_POLL", 11, 0) == 11) {
            ssize_t n = recv(fd, buf, sizeof buf - 1, 0);
            if (n > 0) {
                buf[n] = '\0';
                for (char *p = buf; p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
                    if (strncmp(p, "RSSI=", 5)) continue;   /* line start: not AVG_RSSI= */
                    long v = strtol(p + 5, NULL, 10);
                    if (v < 0 && v > -127) dbm = (int)v;
                    break;
                }
            }
        }
        unlink(me.sun_path);
    }
    close(fd);
    return dbm;
}

/* Fallback: /proc/net/wireless (absent on this vendor kernel; kept for others). */
static int proc_dbm(void) {
    FILE *f = fopen("/proc/net/wireless", "r");
    if (!f) return 0;
    char line[256];
    int dbm = 0;
    while (fgets(line, sizeof line, f)) {
        char *p = strstr(line, "wlan0:");
        float q, lv;
        unsigned st;
        if (p && sscanf(p + 6, " %x %f %f", &st, &q, &lv) == 3 && lv < 0 && lv > -127) dbm = (int)lv;
    }
    fclose(f);
    return dbm;
}

void settings_net_tick(app_ctx_t *ctx) {
    if (!net_backend()) return;
    net_pop_jobs(ctx);
    if (shell_current(ctx) != DOMAIN_SETTINGS) { settings_net_close(); remap_tick(ctx); }   /* left with HOME; an unconfirmed remap still reverts */
    static Uint32 last_status, last_bt;
    static int last_hw = -2;
    Uint32 now = SDL_GetTicks();
    int busy_ui = wifi_ui_open() || (now - net_settings_seen()) < 500u;
    int hw = net_fake_on() ? 1 : sys_hw_wifi_state();
    int changed = (hw != last_hw);
    last_hw = hw;
    /* Top bar: cheap operstate check every 5 s (sys_hw); while up (and only
     * while frames run, i.e. the screen is on), the signal every 15 s from the
     * supplicant's socket or /proc (a full wifi-status only if neither answers). */
    int want = changed || !net_wifi()->known || (busy_ui && now - last_status >= 3000u);
    if (!want && !busy_ui && hw == 1 && now - last_status >= 15000u) {
        static int src = -1;   /* 0 spawn, 1 socket, 2 /proc: logged when it changes */
        int d = net_fake_on() ? 0 : ctrl_dbm(), s = d ? 1 : 0;
        if (!d && !net_fake_on() && (d = proc_dbm()) != 0) s = 2;
        if (s != src) {
            static const char *names[] = {"no in-process reading, pocket-net wifi-status", "wpa_supplicant socket",
                                          "/proc/net/wireless"};
            fprintf(stderr, "[PocketOS] wi-fi signal: %s (%d dBm)\n", names[s], d);
            src = s;
        }
        if (d) { g_poll_dbm = d; last_status = now; }
        else want = 1;
    }
    if (want && !net_busy(J_STATUS)) { spawn1(J_STATUS, "wifi-status"); last_status = now; g_poll_dbm = 0; }
    if (wifi_ui_open()) wifi_panel_tick();
    if ((g_net_panel == NP_BT || g_net_panel == NP_BT_SHEET || g_net_panel == NP_BT_FORGET) && now - last_bt >= 3000u) {
        spawn1(J_BT_STATUS, "bt-status");
        spawn1(J_BT_PAIRED, "bt-paired");
        last_bt = now;
    }
    global_toasts(ctx);
}

void settings_net_open_wifi(app_ctx_t *ctx) {
    if (!net_backend()) { shell_toast(ctx, "Only available on the handheld", 0); return; }
    wifi_panel_open();
}

void settings_net_open_bt(app_ctx_t *ctx) {
    if (!net_backend()) { shell_toast(ctx, "Only available on the handheld", 0); return; }
    bt_panel_open();
}

int settings_net_is_open(void) { return g_net_panel != NP_CLOSED; }

void settings_net_on_action(app_ctx_t *ctx, input_action_t act) {
    if (g_net_panel >= NP_BT) bt_panel_action(ctx, act);
    else if (g_net_panel != NP_CLOSED) wifi_panel_action(ctx, act);
}

void settings_net_render(app_ctx_t *ctx, SDL_Renderer *r) {
    net_mark_settings_visible();
    if (g_net_panel >= NP_BT) bt_panel_draw(ctx, r);
    else if (g_net_panel != NP_CLOSED) wifi_draw(ctx, r);
}

const char *settings_net_hint(void) {
    if (g_net_panel == NP_CLOSED) return NULL;
    return g_net_panel >= NP_BT ? bt_panel_hint() : wifi_panel_hint();
}

int settings_net_available(void) { return net_backend(); }

int settings_net_radio_on(int is_wifi) { return is_wifi ? net_wifi()->enabled : net_bt()->enabled; }

int settings_net_radio_pending(int is_wifi) { return net_busy(is_wifi ? J_WIFI_TOGGLE : J_BT_TOGGLE); }

/* On or off, or what it is being switched to: the radio reports its new state before the job is over, so
 * "the opposite of now" said "Turning off" for a moment while it was turned on. */
static int g_radio_to[2];
int net_radio_to(int is_wifi) {
    if (settings_net_radio_pending(is_wifi)) return g_radio_to[!!is_wifi];
    return is_wifi ? net_wifi()->enabled : net_bt()->enabled;
}

int settings_net_radio_toggle(int is_wifi) {
    if (!net_backend()) return 0;
    const char *to = settings_net_radio_on(is_wifi) ? "off" : "on";
    const char *argv[] = {is_wifi ? "wifi-toggle" : "bt-toggle", to, NULL};
    if (is_wifi) net_quiet();
    if (!settings_net_radio_pending(is_wifi)) g_radio_to[!!is_wifi] = to[1] == 'n';
    return net_spawn(is_wifi ? J_WIFI_TOGGLE : J_BT_TOGGLE, argv, NULL, to);
}

/* Settings row and Control Center tile: the same words. */
const char *settings_net_wifi_summary(void) {
    static char buf[NET_NAME + 24];
    const wifi_status_t *w = net_wifi();
    if (!net_backend() || (w->known && !w->hw)) return "Unavailable";
    if (net_busy(J_WIFI_TOGGLE)) return anim(net_radio_to(1) ? "Turning on" : "Turning off");
    if (!w->known) return ELLIPSIS;
    if (!w->enabled) return "Off";
    if (w->state == WS_CONNECTING || net_busy(J_CONNECT)) return anim("Connecting");
    if (w->state == WS_RECONNECTING) return anim("Reconnecting");
    if (w->state == WS_CONNECTED && w->ssid[0]) {
        if (!net_no_internet(w)) return w->ssid;
        snprintf(buf, sizeof(buf), "%s" DOT "no internet", w->ssid);
        return buf;
    }
    return "Not connected";
}

const char *settings_net_bt_summary(void) {
    const bt_status_t *b = net_bt();
    if (!net_backend()) return "Unavailable";
    if (net_busy(J_BT_TOGGLE)) return anim(net_radio_to(0) ? "Turning on" : "Turning off");
    if (!b->enabled) return "Off";
    return (b->connected && b->device[0]) ? b->device : "On";
}

const char *settings_net_wifi_tile(void) { return settings_net_wifi_summary(); }

const char *settings_net_bt_tile(void) {
    const bt_status_t *b = net_bt();
    if (!net_backend()) return "Unavailable";
    if (net_busy(J_BT_TOGGLE)) return anim(net_radio_to(0) ? "Turning on" : "Turning off");
    if (!b->known) return ELLIPSIS;
    if (!b->enabled) return "Off";
    return (b->connected && b->device[0]) ? b->device : "Not connected";
}

int settings_net_bar_level(void) {
    static int lvl;
    const wifi_status_t *w = net_wifi();
    if (!net_backend() || !w->known || !w->hw) return -1;            /* no adapter: nothing */
    if (!net_fake_on() && sys_hw_wifi_state() < 0) return -1;
    if (!w->enabled) { lvl = 0; return KB_WIFI_OFF; }
    if (w->state != WS_CONNECTED) {
        lvl = 0;
        /* Joining: fill from the inside out, but only while frames are coming
         * anyway (panel open or a job running); the idle 1 fps bar stays still. */
        if ((w->state == WS_CONNECTING || w->state == WS_RECONNECTING || net_busy(J_CONNECT)) && settings_net_animating())
            return 1 + (int)((SDL_GetTicks() / 250u) % 4u);
        return 0;
    }
    lvl = net_signal_level(lvl, g_poll_dbm ? g_poll_dbm : w->dbm);
    return lvl > 0 ? lvl : 1;
}

const char *settings_net_wifi_strip(void) {
    static char buf[32];
    const wifi_status_t *w = net_wifi();
    if (!net_backend() || (w->known && !w->hw)) return "No Wi-Fi";
    if (!w->enabled) return "Wi-Fi off";
    if (w->state == WS_RECONNECTING) return "Wi-Fi reconnecting";
    if (w->state != WS_CONNECTED) return "Wi-Fi not connected";
    if (net_no_internet(w)) return "Wi-Fi" DOT "no internet";
    snprintf(buf, sizeof(buf), "Wi-Fi %s", net_signal_word(settings_net_bar_level()));
    return buf;
}

const char *settings_net_address(void) {
    const wifi_status_t *w = net_wifi();
    return (net_backend() && w->state == WS_CONNECTED) ? w->ip : "";
}

/* Frames only while something moves: a job runs (spinners, "connecting..."),
 * or a join is in progress with the panel open (the bars sweep). An open, still
 * panel redraws on input and the 1 Hz tick (a running job keeps frames coming). */
int settings_net_animating(void) {
    for (int j = 0; j < J_COUNT; ++j) if (net_busy((net_job_t)j)) return 1;
    return settings_net_is_open() && (net_wifi()->state == WS_CONNECTING || net_wifi()->state == WS_RECONNECTING);
}
