/* SPDX-License-Identifier: AGPL-3.0-only */
/* Dev-only stand-in for pocket-net, so desktop snapshots can show the network
 * panels. Active only in snapshot mode (core/dev_mode.h) with POCKET_NET_FAKE:
 *   connected (or 1)  joined to "Home Net"
 *   idle              on, not connected
 *   off               wi-fi off
 *   nohw              no adapter
 *   failed            a saved network rejected its password at auto-join
 * POCKET_NET_FAKE_DBM=<dbm> overrides the joined network's signal reading.
 * Joins resolve after ~1.5 s; a password starting with "wrong" fails. Nothing
 * here touches the host. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_net_priv.h"
#include "core/dev_mode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char ssid[NET_NAME]; int aj, hid, open, seq; } fake_saved_t;

static const struct { const char *ssid; int dbm; const char *sec; } k_scan[] = {
    {"Home Net", -52, "PSK"},        {"Pocket Lab 5G", -60, "PSK"}, {"Corp Secure", -63, "EAP"},
    {"Caf\xC3\xA9 Libre", -70, "OPEN"}, {"Neighbour's Wi-Fi", -76, "PSK"}, {"DIRECT-printer", -84, "PSK"},
};
#define NSCAN ((int)(sizeof(k_scan) / sizeof(k_scan[0])))

static int g_init, g_hw = 1, g_en = 1, g_seq = 10, g_nsaved;
static char g_conn[NET_NAME], g_fail[NET_NAME], g_joining[NET_NAME];
static Uint32 g_join_until;
static fake_saved_t g_saved[8];

static const char *mode(void) { const char *m = getenv("POCKET_NET_FAKE"); return m ? m : ""; }

int net_fake_on(void) { return dev_snapshot_active() && mode()[0]; }

static fake_saved_t *find(const char *s) {
    for (int i = 0; i < g_nsaved; ++i) if (!strcmp(g_saved[i].ssid, s)) return &g_saved[i];
    return NULL;
}

static void save(const char *s, int aj, int open) {
    fake_saved_t *f = find(s);
    if (!f && g_nsaved < 8) f = &g_saved[g_nsaved++];
    if (!f) return;
    snprintf(f->ssid, sizeof(f->ssid), "%s", s);
    f->aj = aj; f->open = open; f->seq = ++g_seq;
}

static void init(void) {
    if (g_init) return;
    g_init = 1;
    save("Office", 1, 0);
    save("Pocket Lab 5G", 0, 0);
    save("Home Net", 1, 0);
    const char *m = mode();
    if (!strcmp(m, "off")) g_en = 0;
    else if (!strcmp(m, "nohw")) g_hw = 0;
    else if (!strcmp(m, "failed")) snprintf(g_fail, sizeof(g_fail), "Home Net");
    else if (strcmp(m, "idle") != 0 && strcmp(m, "reconnecting") != 0) snprintf(g_conn, sizeof(g_conn), "Home Net");
}

static int scan_dbm(const char *s) {
    const char *o = getenv("POCKET_NET_FAKE_DBM");   /* top-bar level under test */
    if (o && o[0]) return atoi(o);
    for (int i = 0; i < NSCAN; ++i) if (!strcmp(k_scan[i].ssid, s)) return k_scan[i].dbm;
    return -61;
}

/* POCKET_NET_FAKE_INET (ok / no_internet / no_gateway) and POCKET_NET_FAKE_DROP
 * (a last-drop line) dress the connected state for snapshots. */
static const char *env_or(const char *k, const char *d) { const char *v = getenv(k); return v ? v : d; }

static void status(char *o, size_t n) {
    const char *st = !g_hw || !g_en ? "off" : "idle", *ssid = "", *ip = "", *reason = "", *since = "", *inet = "";
    int dbm = 0;
    if (g_en && g_hw) {
        if (g_joining[0] && (Sint32)(g_join_until - SDL_GetTicks()) > 0) { st = "connecting"; ssid = g_joining; }
        else if (!strcmp(mode(), "reconnecting")) { st = "reconnecting"; ssid = "Home Net"; }
        else if (g_conn[0]) {
            st = "connected"; ssid = g_conn; ip = "192.168.1.42"; dbm = scan_dbm(g_conn);
            since = "8040"; inet = env_or("POCKET_NET_FAKE_INET", "ok");
        }
        else if (g_fail[0]) { st = "failed"; ssid = g_fail; reason = "wrong_password"; }
    }
    fake_saved_t *f = ssid[0] ? find(ssid) : NULL;
    snprintf(o, n, "hw=%d\nenabled=%d\nstate=%s\nsignal=%d\nip=%s\nsaved=%d\nautojoin=%d\nreason=%s\n"
             "since=%s\ninet=%s\ndrop=%s\nssid=%s\n",
             g_hw, g_en && g_hw, st, dbm, ip, f != NULL, f ? f->aj : 0, reason, since, inet,
             env_or("POCKET_NET_FAKE_DROP", ""), ssid);
}

char *net_fake_exec(const char *const *argv, const char *stdin_data, int *rc, Uint32 *delay_ms) {
    init();
    char *o = calloc(1, 4096);
    const char *cmd = argv[0], *a1 = argv[1] ? argv[1] : "", *a2 = (argv[1] && argv[2]) ? argv[2] : "";
    *rc = 0;
    *delay_ms = 0;
    if (!o) { *rc = 1; return NULL; }
    if (!strcmp(cmd, "wifi-status")) status(o, 4096);
    else if (!strcmp(cmd, "wifi-scan")) {
        size_t len = 0;
        for (int i = 0; g_en && g_hw && i < NSCAN; ++i)
            len += (size_t)snprintf(o + len, 4096 - len, "%s|%d|%s\n", k_scan[i].ssid, k_scan[i].dbm, k_scan[i].sec);
    } else if (!strcmp(cmd, "wifi-saved")) {
        size_t len = 0;
        for (int s = g_seq; s > 0; --s)
            for (int i = 0; i < g_nsaved; ++i)
                if (g_saved[i].seq == s)
                    len += (size_t)snprintf(o + len, 4096 - len, "%d|%d|%s|%s\n", g_saved[i].aj, g_saved[i].hid,
                                            g_saved[i].open ? "OPEN" : "PSK", g_saved[i].ssid);
    } else if (!strcmp(cmd, "wifi-connect")) {
        const char *pw = stdin_data ? stdin_data : "";
        *delay_ms = 1500;
        snprintf(g_joining, sizeof(g_joining), "%s", a1);
        g_join_until = SDL_GetTicks() + 1500;
        g_fail[0] = '\0';
        if (!strncmp(pw, "wrong", 5)) { snprintf(o, 4096, "result=wrong_password\n"); *rc = 1; }
        else if (!strcmp(a2, "hidden") && !find(a1)) { snprintf(o, 4096, "result=unreachable\n"); *rc = 1; }
        else { snprintf(g_conn, sizeof(g_conn), "%s", a1); save(a1, 1, !pw[0] && !find(a1)); snprintf(o, 4096, "result=ok\n"); }
    } else if (!strcmp(cmd, "wifi-forget")) {
        fake_saved_t *f = find(a1);
        if (f) { *f = g_saved[--g_nsaved]; }
        if (!strcmp(g_conn, a1)) g_conn[0] = '\0';
        snprintf(o, 4096, "result=ok\n");
    } else if (!strcmp(cmd, "wifi-autojoin")) {
        fake_saved_t *f = find(a1);
        if (f) f->aj = !strcmp(a2, "on");
        snprintf(o, 4096, f ? "result=ok\n" : "result=not_saved\n");
        *rc = f ? 0 : 1;
    } else if (!strcmp(cmd, "wifi-toggle")) {
        g_en = !strcmp(a1, "on");
        if (!g_en) g_conn[0] = '\0';
        *delay_ms = 400;
        snprintf(o, 4096, "result=ok\n");
    } else if (!strcmp(cmd, "bt-status")) snprintf(o, 4096, "enabled=1\nconnected=1\ndevice=Pocket Buds\n");
    else if (!strcmp(cmd, "bt-paired")) snprintf(o, 4096, "AA:00:00:00:00:01|1:audio-headphones|Pocket Buds\nAA:00:00:00:00:02|0:input-gaming|8BitDo Pro 2\n");
    else if (!strcmp(cmd, "bt-scan")) snprintf(o, 4096, "AA:00:00:00:00:03|JBL Flip 5\nAA:00:00:00:00:04|Xbox Wireless Controller\n"
                                                            "AA:00:00:00:00:05|Sony WH-1000XM5\nAA:00:00:00:00:06|Living Room Speaker\n"
                                                            "AA:00:00:00:00:07|Pixel Buds Pro\nAA:00:00:00:00:08|Car Audio\n");
    else snprintf(o, 4096, "result=ok\n");
    return o;
}
