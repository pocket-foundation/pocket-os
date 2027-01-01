/* SPDX-License-Identifier: AGPL-3.0-only */
/* Bluetooth panel: same pattern as wi-fi, no signal bars (docs/ux/network-settings.md §10).
 * The hardware address is never shown; it is only the key we pass to pocket-net. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_net_priv.h"
#include "core/ui.h"
#include "core/audio_out.h"
#include "core/kb.h"
#include "core/moves.h"
#include "core/icon_data.h"
#include "core/sprite.h"
#include "domains/settings/settings_dots.h"
#include "domains/settings/settings_ui.h"

#include <stdio.h>
#include <string.h>

#define PX 112
#define PY 96
#define PW 800
#define PH 556
#define LIST_Y (PY + 70)
#define VISIBLE 6
#define ELLIPSIS "\xE2\x80\xA6"

typedef struct { int sw, paired, connected; const bt_dev_t *d; } bt_row_t;

static bt_row_t g_rows[1 + 2 * NET_BT_MAX];
static int g_n, g_sel, g_dlg;
static int g_first;   /* first visible row (edge scrolling) */
static char g_focus[24], g_busy_mac[24], g_fail_mac[24];
static int g_scan_seen;

static void build(void) {
    const bt_dev_t *p, *q;
    int np = net_bt_paired(&p), nq = net_bt_nearby(&q);
    g_n = 0;
    g_rows[g_n++] = (bt_row_t){1, 0, 0, NULL};
    if (!net_bt()->enabled && !net_busy(J_BT_TOGGLE)) { g_sel = 0; return; }
    for (int i = 0; i < np; ++i) g_rows[g_n++] = (bt_row_t){0, 1, p[i].connected, &p[i]};
    for (int i = 0; i < nq; ++i) g_rows[g_n++] = (bt_row_t){0, 0, 0, &q[i]};
    for (int i = 0; i < g_n; ++i)
        if (g_rows[i].d && !strcmp(g_rows[i].d->mac, g_focus)) { g_sel = i; return; }
    if (!g_focus[0]) g_sel = 0;
    if (g_sel >= g_n) g_sel = g_n - 1;
}

static void spawn(net_job_t j, const char *cmd, const char *mac, const char *name) {
    const char *argv[] = {cmd, mac, NULL};
    net_spawn(j, argv, NULL, name);
}

static void scan(void) { spawn(J_BT_SCAN, "bt-scan", NULL, NULL); }

void bt_panel_open(void) {
    g_net_panel = NP_BT;
    g_sel = g_first = 0; g_focus[0] = g_fail_mac[0] = '\0';
    g_scan_seen = 0;
    spawn(J_BT_STATUS, "bt-status", NULL, NULL);
    spawn(J_BT_PAIRED, "bt-paired", NULL, NULL);
    scan();
}

void bt_panel_action(app_ctx_t *ctx, input_action_t act) {
    build();
    bt_row_t *r = &g_rows[g_sel];
    if (g_net_panel == NP_BT_FORGET) {
        if (act == ACT_LEFT || act == ACT_RIGHT) g_dlg = !g_dlg;
        else if (act == ACT_BACK) g_net_panel = NP_BT_SHEET;
        else if (act == ACT_CONFIRM && g_dlg == 0) g_net_panel = NP_BT_SHEET;
        else if (act == ACT_CONFIRM && r->d) { spawn(J_BT_FORGET, "bt-forget", r->d->mac, r->d->name); g_net_panel = NP_BT; }
        return;
    }
    if (g_net_panel == NP_BT_SHEET) {
        if (act == ACT_BACK || act == ACT_QUICK) g_net_panel = NP_BT;
        else if (act == ACT_CONFIRM) { g_dlg = 0; g_net_panel = NP_BT_FORGET; }
        return;
    }
    if (act == ACT_BACK || act == ACT_QUICK) { g_net_panel = NP_CLOSED; return; }
    if (ui_list_nav(act, &g_sel, g_n, 5)) {
        snprintf(g_focus, sizeof(g_focus), "%s", g_rows[g_sel].d ? g_rows[g_sel].d->mac : "");
        return;
    }
    if (act == ACT_CTX && net_bt()->enabled) { g_fail_mac[0] = '\0'; scan(); shell_toast(ctx, "Looking for devices" ELLIPSIS, 0); return; }
    if (r->sw) { if (act == ACT_CONFIRM) settings_net_radio_toggle(0); return; }
    if (act == ACT_SEC && r->paired) { g_net_panel = NP_BT_SHEET; return; }
    if (act != ACT_CONFIRM || g_busy_mac[0]) return;
    snprintf(g_busy_mac, sizeof(g_busy_mac), "%s", r->d->mac);
    g_fail_mac[0] = '\0';
    if (!r->paired) spawn(J_BT_PAIR, "bt-pair", r->d->mac, r->d->name);
    else if (r->connected) spawn(J_BT_DISCONNECT, "bt-disconnect", r->d->mac, r->d->name);
    else spawn(J_BT_CONNECT, "bt-connect", r->d->mac, r->d->name);
}

void bt_on_result(app_ctx_t *ctx, net_job_t j, int rc, const char *res, const char *arg) {
    char msg[96];
    (void)res;
    if (j == J_BT_SCAN) { g_scan_seen = 1; return; }
    if (j == J_BT_TOGGLE) {
        shell_toast(ctx, rc ? "Bluetooth isn't available on this device." : (!strcmp(arg, "on") ? "Bluetooth on" : "Bluetooth off"), rc != 0);
        spawn(J_BT_STATUS, "bt-status", NULL, NULL);
        if (rc == 0 && !strcmp(arg, "on") && g_net_panel == NP_BT) { spawn(J_BT_PAIRED, "bt-paired", NULL, NULL); scan(); }
        return;
    }
    if (j != J_BT_PAIR && j != J_BT_CONNECT && j != J_BT_DISCONNECT && j != J_BT_FORGET) return;
    if (rc != 0 && j != J_BT_FORGET) snprintf(g_fail_mac, sizeof(g_fail_mac), "%s", g_busy_mac);
    g_busy_mac[0] = '\0';
    if (j == J_BT_PAIR && rc) shell_toast(ctx, "Couldn't pair. Put the device in pairing mode and try again.", 1);
    else if (j == J_BT_FORGET) { snprintf(msg, sizeof(msg), "Forgot %.40s", arg); shell_toast(ctx, msg, rc != 0); }
    else if (rc == 0) {
        snprintf(msg, sizeof(msg), j == J_BT_DISCONNECT ? "Disconnected from %.40s" : "Connected to %.40s", arg);
        shell_toast(ctx, msg, 0);
    }
    spawn(J_BT_STATUS, "bt-status", NULL, NULL);
    spawn(J_BT_PAIRED, "bt-paired", NULL, NULL);
    if (j == J_BT_PAIR || j == J_BT_FORGET) scan();
}

const char *bt_panel_hint(void) {
    build();
    if (g_net_panel == NP_BT_FORGET) return "[A] choose  [B] cancel";
    if (g_net_panel == NP_BT_SHEET) return "[A] forget  [B] back";
    const bt_row_t *r = &g_rows[g_sel];
    if (r->sw) return net_bt()->enabled ? "[A] turn off  [B] back" : "[A] turn on  [B] back";
    if (!r->paired) return "[A] pair  [X] scan again  [B] back";
    return r->connected ? "[A] disconnect  [Y] options  [X] scan again  [B] back"
                        : "[A] connect  [Y] options  [X] scan again  [B] back";
}

/* Console ui (docs/ux/console-ui.md): full panel, PNL_ROW_H rows with an icon tile. */
static const char *dev_sub(const bt_row_t *b, int *fail) {
    int busy = !strcmp(g_busy_mac, b->d->mac);
    *fail = !strcmp(g_fail_mac, b->d->mac);
    return busy ? "Connecting" ELLIPSIS : *fail ? "Couldn't connect"
         : !b->paired ? "Not paired"
         : b->connected && audio_out_bt() && !strcmp(audio_out_name(), b->d->name) ? "Connected, playing audio"
         : b->connected ? "Connected" : "Paired";
}

/* Row icon by device class: BlueZ's Icon when bt-paired sent it, else a guess from the name. */
static int has_word(const char *name, const char *const *w) {
    char low[NET_NAME];
    kb_lower(low, sizeof(low), name);
    for (; *w; ++w) if (strstr(low, *w)) return 1;
    return 0;
}

static int dev_icon(const bt_dev_t *d) {
    static const char *const pads[] = {"controller", "gamepad", "8bitdo", "xbox", "dualsense", "dualshock",
                                       "joy-con", "pro 2", NULL};
    static const char *const ears[] = {"bud", "headphone", "headset", "airpods", "earbud", "speaker", "wh-", NULL};
    if (!strncmp(d->icon, "input-gaming", 12)) return ICON_CTRL;
    if (!strncmp(d->icon, "audio-", 6)) return ICON_PHONES;
    if (d->icon[0]) return ICON_BT;
    return has_word(d->name, pads) ? ICON_CTRL : has_word(d->name, ears) ? ICON_PHONES : ICON_BT;
}

static void row_c(app_ctx_t *ctx, SDL_Renderer *r, const bt_row_t *b, int ry, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int in = ui_dots() ? 12 : 16, x = PNL_X + in, w = PNL_W - 2 * in, h = PNL_ROW_H, cy = ry + h / 2, rx = x + w - (ui_dots() ? 18 : 24), t = ui_m()->icon_tile;
    int lp = pn_label_px(), sp = pn_sub_px(), vp = pn_value_px(), inv = kb_row_focused(foc);
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    SDL_Color glyph = ui_dots() ? fg : inv ? th->inv_fill : th->text;
    if (ui_dots()) settings_dots_plate(r, th, x, ry, w, h, foc);
    else {
        kb_row(r, th, x, ry, w, h, foc);
        draw_rrect(r, x + 12, cy - t / 2, t, t, 16, inv ? th->inv_fg : th->surface_2);
    }
    int tx = x + 12 + t + (ui_dots() ? 12 : 20);
    if (b->sw) {
        int pend = net_busy(J_BT_TOGGLE), on = net_radio_to(0);
        int tw = kb_toggle_w(), tgh = kb_toggle_h();
        sprite_icon(r, ICON_BT, ui_m()->icon_px, x + 12 + t / 2, cy, glyph);
        font_draw(f, r, "Bluetooth", tx, kb_ty(cy, lp), lp, FONT_SEMIBOLD, fg);
        if (ui_dots() && !pend) { settings_dots_switch(ctx, r, MV_M_BT, on, rx, cy, foc); return; }
        kb_toggle(r, th, rx - tw, cy - tgh / 2, on);
        font_draw_right(f, r, pend ? ELLIPSIS : (on ? "On" : "Off"), rx - tw - 14, kb_ty(cy, vp), vp, FONT_MEDIUM, fg);
        return;
    }
    int fail;
    const char *sub = dev_sub(b, &fail);
    sprite_icon(r, dev_icon(b->d), ui_m()->icon_px, x + 12 + t / 2, cy, glyph);
    font_draw_ellipsis(f, r, b->d->name, tx, kb_ty(cy - sp * 6 / 10 - 2, lp), rx - tx, lp, FONT_SEMIBOLD, fg);
    font_draw_ellipsis(f, r, sub, tx, kb_ty(cy + lp * 6 / 10 + 2, sp), rx - tx, sp, FONT_MEDIUM,
                       fail && !inv ? th->danger_ink : mu);
}

static void row(app_ctx_t *ctx, SDL_Renderer *r, const bt_row_t *b, int ry, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int cy = ry + 34, rx = PX + PW - 42;
    if (foc) kb_focus_row(r, th, PX + 20, ry, PW - 40, 68);
    if (b->sw) {
        int pend = net_busy(J_BT_TOGGLE), on = net_radio_to(0);
        font_draw(f, r, "Bluetooth", PX + 42, kb_ty(cy, 22), 22, FONT_SEMIBOLD, kb_row_fg(th, foc));
        kb_toggle(r, th, rx - KB_TOGGLE_W, cy - KB_TOGGLE_H / 2, on);
        font_draw_right(f, r, pend ? ELLIPSIS : (on ? "On" : "Off"), rx - KB_TOGGLE_W - 14, kb_ty(cy, 18), 18, FONT_MEDIUM, kb_row_fg(th, foc));
        return;
    }
    int busy = !strcmp(g_busy_mac, b->d->mac), fail = !strcmp(g_fail_mac, b->d->mac);
    const char *sub = busy ? "Connecting" ELLIPSIS : fail ? "Couldn't connect"
                    : !b->paired ? "Not paired"
                    : b->connected && audio_out_bt() && !strcmp(audio_out_name(), b->d->name) ? "Connected, playing audio"
                    : b->connected ? "Connected" : "Paired";
    font_draw_ellipsis(f, r, b->d->name, PX + 42, kb_ty(ry + 24, 22), PW - 84, 22, FONT_SEMIBOLD, kb_row_fg(th, foc));
    font_draw(f, r, sub, PX + 42, kb_ty(ry + 50, 16), 16, FONT_MEDIUM, fail && !kb_row_focused(foc) ? th->danger_ink : kb_row_muted(th, foc));
}

void bt_panel_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    build();
    int con = ui_console();
    int px = con ? PNL_X : PX, py = con ? PNL_Y : PY, pw = con ? PNL_W : PW, ph = con ? PNL_H : PH;
    int hy = py + (ui_dots() ? 40 : con ? 50 : 36), tp = con ? pn_title_px() : 24, np = con ? pn_sub_px() : 18;
    int vis = con ? ui_rows_fit(PNL_H - PNL_HEAD - 16, PNL_ROW_H, PNL_PITCH - PNL_ROW_H) : VISIBLE;
    int ly = con ? PNL_LIST_Y : LIST_Y, pitch = con ? PNL_PITCH : 76;
    int over = g_net_panel != NP_BT;
    if (over) kb_focus_suppress(1);
    if (ui_dots()) settings_dots_page(ctx, r, "Bluetooth", NULL);
    else kb_panel(r, th, px, py, pw, ph);
    if (!ui_dots()) font_draw(f, r, "Bluetooth", px + 28, kb_ty(hy, tp), tp, FONT_SEMIBOLD, th->text);
    if (net_bt()->enabled) {   /* output indicator (docs/bluetooth-audio.md) */
        char out[128];
        snprintf(out, sizeof(out), "Audio: %.96s", audio_out_bt() ? audio_out_name() : "This device");
        int w = font_measure(f, out, np, FONT_MEDIUM), maxw = pw / 2;
        if (w > maxw) w = maxw;
        font_draw_ellipsis(f, r, out, px + pw - 28 - w, kb_ty(hy, np), maxw, np, FONT_MEDIUM, th->muted);
    }
    ui_scroll_follow(&g_first, g_sel, vis, g_n);
    int first = g_first;
    for (int i = first; i < g_n && i < first + vis; ++i) {
        if (con) row_c(ctx, r, &g_rows[i], ly + (i - first) * pitch, i == g_sel);
        else row(ctx, r, &g_rows[i], ly + (i - first) * pitch, i == g_sel);
    }
    int shown = g_n < vis ? g_n : vis;
    int my = con ? ly + shown * pitch + 60 : LIST_Y + g_n * 76 + 56;
    if (!con && my < PY + 300) my = PY + 300;
    const char *big = NULL, *small = NULL;
    if (!net_bt()->enabled && !net_busy(J_BT_TOGGLE)) { big = "Bluetooth is off"; small = "Turn it on to see devices."; }
    else if (g_n == 1 && (net_busy(J_BT_SCAN) || !g_scan_seen)) big = "Looking for devices" ELLIPSIS;
    else if (g_n == 1) { big = "No devices found"; small = "Put your device in pairing mode, then press X."; }
    int bp = con ? pn_value_px() : 22, sp = con ? pn_sub_px() : 18;
    if (big) font_draw_center(f, r, big, px + pw / 2, kb_ty(my, bp), bp, FONT_MEDIUM, th->muted);
    if (small) font_draw_center(f, r, small, px + pw / 2, kb_ty(my + (con ? 40 : 34), sp), sp, FONT_MEDIUM, th->muted);
    if (!over) return;
    kb_focus_suppress(0);
    const bt_row_t *b = &g_rows[g_sel];
    if (!b->d) { g_net_panel = NP_BT; return; }
    int dlg = g_net_panel == NP_BT_FORGET, sw = con ? 760 : 560, sx = (SCREEN_W - sw) / 2, sy = con ? 200 : 230;
    int sh = con ? 128 + PNL_ROW_H + 28 : 236;
    if (dlg) kb_focus_suppress(1);
    kb_panel(r, th, sx, sy, sw, sh);
    font_draw_ellipsis(f, r, b->d->name, sx + 28, kb_ty(sy + (con ? 46 : 40), tp), sw - 56, tp, FONT_SEMIBOLD, th->text);
    font_draw(f, r, b->connected ? "Connected" : "Paired", sx + 28, kb_ty(sy + (con ? 86 : 76), np), np, FONT_MEDIUM, th->muted);
    net_sheet_row(ctx, r, sx + 16, sy + 128, sw - 32, "Forget this device", NULL, -1, 1, 1);
    if (!dlg) return;
    kb_focus_suppress(0);
    char t[96];
    snprintf(t, sizeof(t), "Forget \"%s\"?", b->d->name);
    net_confirm_draw(ctx, r, t, "You'll need to pair it again.", "", g_dlg);
}
