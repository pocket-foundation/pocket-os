/* SPDX-License-Identifier: AGPL-3.0-only */
/* Wi-Fi panel: row model, focus that follows the network name, joins, and the
 * keyboard / add-network flow (docs/ux/network-settings.md §4, §7). */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_net_priv.h"
#include "core/kb.h"

#include <stdio.h>
#include <string.h>

#define MAX_ROWS (2 + NET_SCAN_MAX + NET_SAVED_MAX + 1)

static wifi_row_t g_rows[MAX_ROWS];
static int g_nrows, g_sel;
static int g_focus_kind = -1;            /* -1 = opening focus not settled yet */
static char g_focus[NET_NAME];
static Uint32 g_last_scan;
static char g_join[NET_NAME];            /* join in flight */
static int g_join_hidden;
static char g_pass[64];                  /* typed password, memory only, until the result */
static char g_fail_name[NET_NAME], g_fail[24];
static int g_add_step;                   /* 0, 1 = name, 2 = password */
static int g_kbd_hidden;                 /* the keyboard is for a hidden network */
static char g_add_name[NET_NAME];
static struct { char name[NET_NAME]; int lvl; } g_lv[48];

static void wipe_pass(void) { volatile char *v = g_pass; for (size_t i = 0; i < sizeof(g_pass); ++i) v[i] = 0; }

static int level_for(const char *name, int dbm) {
    int free_i = -1;
    for (int i = 0; i < 48; ++i) {
        if (!g_lv[i].name[0]) { if (free_i < 0) free_i = i; continue; }
        if (!strcmp(g_lv[i].name, name)) return g_lv[i].lvl = net_signal_level(g_lv[i].lvl, dbm);
    }
    int lv = net_signal_level(0, dbm);
    if (free_i >= 0) { snprintf(g_lv[free_i].name, NET_NAME, "%s", name); g_lv[free_i].lvl = lv; }
    return lv;
}

static const wifi_scan_t *scan_find(const char *name) {
    const wifi_scan_t *s;
    int n = net_scan_list(&s);
    for (int i = 0; i < n; ++i) if (!strcmp(s[i].ssid, name)) return &s[i];
    return NULL;
}

static const wifi_saved_t *saved_find(const char *name) {
    const wifi_saved_t *s;
    int n = net_saved_list(&s);
    for (int i = 0; i < n; ++i) if (!strcmp(s[i].ssid, name)) return &s[i];
    return NULL;
}

static int have_row(const char *name) {
    for (int i = 0; i < g_nrows; ++i) if (g_rows[i].kind == WR_NET && !strcmp(g_rows[i].name, name)) return 1;
    return 0;
}

static void add_net(const char *name, wifi_net_kind_t nk, int dbm_override) {
    if (!name[0] || have_row(name) || g_nrows >= MAX_ROWS - 1) return;
    wifi_row_t *r = &g_rows[g_nrows++];
    memset(r, 0, sizeof(*r));
    r->kind = WR_NET;
    r->nk = nk;
    snprintf(r->name, sizeof(r->name), "%s", name);
    const wifi_scan_t *sc = scan_find(name);
    const wifi_saved_t *sv = saved_find(name);
    r->dbm = dbm_override ? dbm_override : (sc ? sc->dbm : 0);
    r->level = r->dbm ? level_for(name, r->dbm) : 0;
    r->secured = sc ? strcmp(sc->sec, "OPEN") != 0 : (sv ? !sv->open : 1);
    r->unsupported = sc && strcmp(sc->sec, "PSK") != 0 && strcmp(sc->sec, "OPEN") != 0;
    r->saved = sv != NULL;
    r->autojoin = sv ? sv->autojoin : 0;
    if (g_fail_name[0] && !strcmp(g_fail_name, name)) r->fail = g_fail;
}

static void build(void) {
    const wifi_status_t *w = net_wifi();
    g_nrows = 0;
    if (w->known && !w->hw) return;
    memset(&g_rows[0], 0, sizeof(g_rows[0]));
    g_rows[g_nrows++].kind = WR_SWITCH;
    int on = w->enabled || (net_busy(J_WIFI_TOGGLE) && !w->enabled);
    if (!on || (net_busy(J_WIFI_TOGGLE) && w->enabled)) return;
    /* Row 2: the join in flight, the connected network, one rejoining after a drop, or a failed one. */
    if (net_busy(J_CONNECT)) {
        add_net(g_join, WN_CURRENT, 0);
        if (g_nrows > 1) g_rows[g_nrows - 1].st = WS_CONNECTING;
    } else if ((w->state == WS_CONNECTED || w->state == WS_CONNECTING || w->state == WS_FAILED
                || w->state == WS_RECONNECTING) && w->ssid[0]) {
        add_net(w->ssid, WN_CURRENT, w->state == WS_CONNECTED ? w->dbm : 0);
        wifi_row_t *r = &g_rows[g_nrows - 1];
        r->st = w->state;
        if (w->state == WS_FAILED && !r->fail) r->fail = "wrong_password";
    } else if (g_fail_name[0]) {
        add_net(g_fail_name, WN_CURRENT, 0);
        g_rows[g_nrows - 1].st = WS_FAILED;
    }
    const wifi_saved_t *sv;
    const wifi_scan_t *sc;
    int ns = net_saved_list(&sv), nc = net_scan_list(&sc);
    for (int i = 0; i < ns; ++i) if (scan_find(sv[i].ssid)) add_net(sv[i].ssid, WN_SAVED_IN, 0);
    for (int i = 0; i < nc; ++i) add_net(sc[i].ssid, WN_OTHER, 0);
    for (int i = 0; i < ns; ++i) add_net(sv[i].ssid, WN_SAVED_OUT, 0);
    memset(&g_rows[g_nrows], 0, sizeof(g_rows[0]));
    g_rows[g_nrows++].kind = WR_ADD;
}

static void remember_focus(void) {
    if (g_sel < 0 || g_sel >= g_nrows) return;
    g_focus_kind = (int)g_rows[g_sel].kind;
    snprintf(g_focus, sizeof(g_focus), "%s", g_rows[g_sel].name);
}

/* Rebuilds rows and puts focus back on the same network (or the opening focus). */
static void sync_rows(void) {
    build();
    if (g_focus_kind < 0) {   /* opening focus: connected network, else first network, else the switch */
        g_sel = 0;
        for (int i = 0; i < g_nrows; ++i)
            if (g_rows[i].kind == WR_NET) { g_sel = i; break; }
        if (net_scan_seen()) remember_focus();
        return;
    }
    for (int i = 0; i < g_nrows; ++i)
        if ((int)g_rows[i].kind == g_focus_kind && (g_focus_kind != WR_NET || !strcmp(g_rows[i].name, g_focus))) {
            g_sel = i;
            return;
        }
    if (g_sel >= g_nrows) g_sel = g_nrows - 1;
    if (g_sel < 0) g_sel = 0;
}

int wifi_rows(const wifi_row_t **out, int *sel) { sync_rows(); *out = g_rows; *sel = g_sel; return g_nrows; }

int wifi_find(const char *name, wifi_row_t *out) {
    for (int i = 0; i < g_nrows; ++i)
        if (g_rows[i].kind == WR_NET && !strcmp(g_rows[i].name, name)) { *out = g_rows[i]; return 1; }
    return 0;
}

int wifi_toggle_pending(void) { return net_busy(J_WIFI_TOGGLE); }

/* The XR829 drops the link when it scans while associated (missed beacons,
 * "Connection to AP lost"), so a connected radio is only asked for a fresh
 * scan on an explicit Y; otherwise pocket-net returns the supplicant's
 * last results. */
static void spawn_scan_mode(int fresh) {
    const char *a[] = {"wifi-scan", fresh ? "fresh" : NULL, NULL}, *b[] = {"wifi-saved", NULL};
    if (net_busy(J_SCAN)) return;
    net_spawn(J_SCAN, a, NULL, NULL);
    net_spawn(J_SAVED, b, NULL, NULL);
    g_last_scan = SDL_GetTicks();
}
static void spawn_scan(void) { spawn_scan_mode(0); }

static void spawn_status(void) { const char *a[] = {"wifi-status", NULL}; net_spawn(J_STATUS, a, NULL, NULL); }

static void close_panel(void);

void wifi_panel_open(void) {
    g_net_panel = NP_WIFI;
    g_focus_kind = -1;
    g_sel = 0;
    g_fail_name[0] = '\0';
    g_add_step = 0;
    net_scan_reset();
    spawn_status();
    spawn_scan();
}

/* Status every 3 s is the shell tick's job; scans every 10 s, never while busy. */
void wifi_panel_tick(void) {
    const wifi_status_t *w = net_wifi();
    if (g_net_panel != NP_WIFI || !w->enabled || net_busy(J_CONNECT) || net_busy(J_WIFI_TOGGLE)) return;
    if (w->state == WS_CONNECTED || w->state == WS_CONNECTING || w->state == WS_RECONNECTING) return;   /* no background scans while joined or rejoining */
    if (SDL_GetTicks() - g_last_scan >= 15000u) spawn_scan();
}

void settings_net_close(void) {
    if (g_net_panel >= NP_BT) g_net_panel = NP_CLOSED;
    else if (g_net_panel != NP_CLOSED) close_panel();
}

static void close_panel(void) {
    g_net_panel = NP_CLOSED;
    g_fail_name[0] = '\0';
    g_add_step = 0;
    wipe_pass();
    osk_reset();
}

static void start_join(const char *name_in, const char *pass, int hidden) {
    char name[NET_NAME];
    snprintf(name, sizeof(name), "%s", name_in);   /* name_in may be g_join itself */
    snprintf(g_join, sizeof(g_join), "%s", name);
    g_join_hidden = hidden;
    g_fail_name[0] = '\0';
    if (pass != g_pass) snprintf(g_pass, sizeof(g_pass), "%s", pass ? pass : "");
    const char *argv[] = {"wifi-connect", name, hidden ? "hidden" : NULL, NULL};
    net_quiet();
    if (!net_spawn(J_CONNECT, argv, g_pass, name)) return;
    g_net_panel = NP_WIFI;
    g_focus_kind = WR_NET;
    snprintf(g_focus, sizeof(g_focus), "%s", name);
}

static void open_keyboard(const char *name, const char *initial, const char *msg, int err, int hidden) {
    if (name != g_join) snprintf(g_join, sizeof(g_join), "%s", name);
    g_kbd_hidden = hidden;
    osk_open(0, name, initial, g_add_step == 2, msg, err);
    g_net_panel = NP_OSK;
}

static void osk_event(app_ctx_t *ctx, osk_event_t ev) {
    (void)ctx;
    if (ev == OSK_CANCEL) {
        if (g_add_step == 2) { g_add_step = 1; osk_open(1, "", g_add_name, 0, "", 0); return; }
        g_add_step = 0;
        osk_wipe();
        g_net_panel = NP_WIFI;
        return;
    }
    if (ev != OSK_SUBMIT) return;
    if (g_add_step == 1) {
        snprintf(g_add_name, sizeof(g_add_name), "%s", osk_text());
        g_add_step = 2;
        open_keyboard(g_add_name, "", "Leave empty if the network has no password.", 0, 1);
        return;
    }
    snprintf(g_pass, sizeof(g_pass), "%s", osk_text());
    osk_wipe();
    g_add_step = 0;
    start_join(g_join, g_pass, g_kbd_hidden);
}

static void activate(app_ctx_t *ctx, const wifi_row_t *r, int is_y) {
    if (r->kind == WR_SWITCH) { if (!is_y) settings_net_radio_toggle(1); return; }
    if (r->kind == WR_ADD) {
        if (is_y) return;
        g_add_step = 1;
        osk_open(1, "", "", 0, "", 0);
        g_net_panel = NP_OSK;
        return;
    }
    if (r->st == WS_CONNECTING) return;
    /* Connecting with no join in flight = joined, no address yet: options (forget) instead of a dead end. */
    if (r->st == WS_CONNECTED || r->st == WS_CONNECTING || r->st == WS_RECONNECTING || r->nk == WN_SAVED_OUT) { wifi_sheet_open(r->name); return; }
    if (is_y) { if (r->saved) wifi_sheet_open(r->name); return; }
    if (r->unsupported) { shell_toast(ctx, "PocketOS can't join this kind of network.", 0); return; }
    if (r->fail && !strcmp(r->fail, "wrong_password")) { open_keyboard(r->name, g_pass, "", 0, 0); return; }
    int retry = r->fail && !strcmp(g_fail_name, r->name) && (r->saved || g_pass[0] || !r->secured);
    if (r->saved || !r->secured || retry) { start_join(r->name, retry ? g_pass : "", 0); return; }
    wipe_pass();
    open_keyboard(r->name, "", "", 0, 0);
}

void wifi_panel_action(app_ctx_t *ctx, input_action_t act) {
    if (g_net_panel == NP_OSK) { osk_event(ctx, osk_action(act)); return; }
    if (g_net_panel == NP_SHEET || g_net_panel == NP_FORGET) { wifi_sheet_action(ctx, act); return; }
    sync_rows();
    const wifi_row_t *r = (g_sel < g_nrows) ? &g_rows[g_sel] : NULL;
    if (act == ACT_QUICK) { close_panel(); return; }   /* the shell then opens the Control Center */
    if (act == ACT_BACK) {
        if (r && r->st == WS_CONNECTING && net_busy(J_CONNECT)) {
            const char *argv[] = {"wifi-cancel", NULL};
            net_spawn(J_CANCEL, argv, NULL, NULL);
            return;
        }
        close_panel();
        return;
    }
    if (!r) return;
    if (r->st == WS_CONNECTING && net_busy(J_CONNECT)) {   /* only B (cancel) works on the joining row... */
        if (act != ACT_UP && act != ACT_DOWN && act != ACT_L2 && act != ACT_R2) return;
    }
    int step = (act == ACT_UP) ? -1 : (act == ACT_DOWN) ? 1 : (act == ACT_L2) ? -5 : (act == ACT_R2) ? 5 : 0;
    if (step) {
        g_sel += step;
        if (g_sel < 0) g_sel = 0;
        if (g_sel >= g_nrows) g_sel = g_nrows - 1;
        remember_focus();
        return;
    }
    if (act == ACT_CTX && r->kind != WR_SWITCH && net_wifi()->enabled) {
        if (net_busy(J_SCAN)) return;   /* scan again only once the running scan is done */
        shell_toast(ctx, "Looking for networks\xE2\x80\xA6", 0);
        g_fail_name[0] = '\0';
        spawn_scan_mode(1);
        return;
    }
    if (act == ACT_CONFIRM || act == ACT_SEC) activate(ctx, r, act == ACT_SEC);
}

const char *wifi_panel_hint(void) {
    if (g_net_panel == NP_OSK) return osk_hint();
    if (g_net_panel == NP_SHEET || g_net_panel == NP_FORGET) return wifi_sheet_hint();
    sync_rows();
    if (g_nrows == 0) return "[B] back";
    const wifi_row_t *r = &g_rows[g_sel];
    if (r->kind == WR_SWITCH) return net_wifi()->enabled ? "[A] turn off  [B] back" : "[A] turn on  [B] back";
    if (r->st == WS_CONNECTING && net_busy(J_CONNECT)) return "[B] cancel";
    const char *a = r->kind == WR_ADD ? "[A] add"
                  : (r->st == WS_CONNECTED) ? "[A] details"
                  : (r->st == WS_CONNECTING || r->st == WS_RECONNECTING || r->nk == WN_SAVED_OUT) ? "[A] options"
                  : r->saved ? "[A] join  [Y] options" : "[A] join";
    static char hint[96];
    snprintf(hint, sizeof(hint), "%s%s  [B] back", a, net_busy(J_SCAN) ? "" : "  [X] scan again");
    return hint;
}

static void set_fail(const char *name, const char *why) {
    snprintf(g_fail_name, sizeof(g_fail_name), "%s", name);
    snprintf(g_fail, sizeof(g_fail), "%s", why);
}

void wifi_on_result(app_ctx_t *ctx, net_job_t j, int rc, const char *res, const char *arg) {
    char msg[96];
    if (j == J_CONNECT) {
        int hidden = g_join_hidden;
        if (!strcmp(res, "ok")) {
            snprintf(msg, sizeof(msg), "Connected to %.24s", arg);
            shell_toast(ctx, msg, 0);
            wipe_pass();
        } else if (!strcmp(res, "wrong_password")) {
            set_fail(arg, "wrong_password");
            if (g_net_panel == NP_WIFI) open_keyboard(arg, g_pass, "Wrong password. Check it and try again.", 1, hidden);
        } else if (!strcmp(res, "unreachable")) {
            set_fail(arg, "unreachable");
            shell_toast(ctx, hidden ? "Couldn't find that network. Check the name and try again."
                                    : "Couldn't reach the network. Move closer and try again.", 1);
        } else if (!strcmp(res, "no_address")) {
            set_fail(arg, "no_address");
            shell_toast(ctx, "Joined, but got no device address. Restart the router.", 1);
        } else if (!strcmp(res, "unsupported")) shell_toast(ctx, "PocketOS can't join this kind of network.", 0);
        else if (!strcmp(res, "no_hardware")) shell_toast(ctx, "Wi-Fi isn't available on this device.", 1);
        else if (strcmp(res, "cancelled") != 0 && rc != 0) { set_fail(arg, "unreachable"); }
        spawn_status();
        spawn_scan();
    } else if (j == J_WIFI_TOGGLE) {
        if (rc == 0) shell_toast(ctx, !strcmp(arg, "on") ? "Wi-Fi on" : "Wi-Fi off", 0);
        else shell_toast(ctx, "Wi-Fi isn't available on this device.", 1);
        net_scan_reset();
        spawn_status();
        if (!strcmp(arg, "on") && g_net_panel == NP_WIFI) spawn_scan();
    } else if (j == J_FORGET || j == J_AUTOJOIN) {
        if (j == J_FORGET) snprintf(msg, sizeof(msg), "Forgot %.40s", arg);
        if (j == J_FORGET || rc != 0) shell_toast(ctx, j == J_FORGET ? msg : "Couldn't change auto-join", rc != 0);
        spawn_status();
        const char *b[] = {"wifi-saved", NULL};
        net_spawn(J_SAVED, b, NULL, NULL);
    }
}
