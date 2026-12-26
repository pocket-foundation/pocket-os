/* SPDX-License-Identifier: AGPL-3.0-only */
/* Network detail sheet and forget dialog (docs/ux/network-settings.md §5, §6). */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_net_priv.h"
#include "core/kb.h"
#include "core/icon_data.h"
#include "core/sprite.h"
#include "domains/settings/settings_ui.h"
#include "core/prefs.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define SY 190
#define SW 560
#define SH 368
#define DOT " \xC2\xB7 "

static char g_name[NET_NAME];
static int g_row;            /* 0 = auto-join, 1 = forget (the only row for a network that isn't saved) */
static int g_dlg;            /* 0 = cancel, 1 = forget */
static int g_aj_override = -1;

/* A network that isn't saved (joined, no address yet) has no auto-join: forget = disconnect. */
static int sheet_saved(void) {
    wifi_row_t row;
    return wifi_find(g_name, &row) ? row.saved : 1;   /* not listed = a saved one out of range */
}

void wifi_sheet_open(const char *name) {
    snprintf(g_name, sizeof(g_name), "%s", name);
    g_row = sheet_saved() ? 0 : 1;
    g_aj_override = -1;
    g_net_panel = NP_SHEET;
}

static int autojoin_now(const wifi_row_t *r) {
    if (g_aj_override >= 0 && r->autojoin != g_aj_override && net_busy(J_AUTOJOIN)) return g_aj_override;
    if (g_aj_override >= 0 && r->autojoin == g_aj_override) g_aj_override = -1;
    return g_aj_override >= 0 ? g_aj_override : r->autojoin;
}

void wifi_sheet_action(app_ctx_t *ctx, input_action_t act) {
    wifi_row_t row;
    int have = wifi_find(g_name, &row);
    if (g_net_panel == NP_FORGET) {
        if (act == ACT_LEFT || act == ACT_RIGHT) { g_dlg = !g_dlg; return; }
        if (act == ACT_BACK) { g_net_panel = NP_SHEET; return; }
        if (act != ACT_CONFIRM) return;
        if (g_dlg == 0) { g_net_panel = NP_SHEET; return; }
        const char *argv[] = {"wifi-forget", g_name, NULL};
        net_quiet();
        net_spawn(J_FORGET, argv, NULL, g_name);
        g_net_panel = NP_WIFI;
        return;
    }
    if (act == ACT_BACK || act == ACT_QUICK) { g_net_panel = NP_WIFI; return; }
    if (act == ACT_UP) { if (sheet_saved()) g_row = 0; return; }
    if (act == ACT_DOWN) { g_row = 1; return; }
    if (act != ACT_CONFIRM) return;
    if (g_row == 1) { g_dlg = 0; g_net_panel = NP_FORGET; return; }
    if (!have) return;
    int to = !autojoin_now(&row);
    const char *argv[] = {"wifi-autojoin", g_name, to ? "on" : "off", NULL};
    if (net_spawn(J_AUTOJOIN, argv, NULL, g_name)) {
        g_aj_override = to;
        shell_toast(ctx, to ? "Auto-join on" : "Auto-join off", 0);
    }
}

const char *wifi_sheet_hint(void) {
    if (g_net_panel == NP_FORGET) return "[A] choose  [B] cancel";
    return g_row == 0 ? "[A] change  [B] back" : "[A] forget  [B] back";
}

void net_confirm_draw(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *l1,
                      const char *l2, int sel) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console();
    int w = con ? 720 : 500, h = con ? 330 : 240, x = (SCREEN_W - w) / 2, y = con ? 200 : 264;
    int tp = con ? pn_title_px() : 24, bp = con ? pn_body_px() : 18, kp = pn_key_px(), kh = pn_key_h();
    kb_panel(r, th, x, y, w, h);
    font_draw_ellipsis(f, r, title, x + 28, kb_ty(y + (con ? 52 : 44), tp), w - 56, tp, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(f, r, l1, x + 28, kb_ty(y + (con ? 106 : 90), bp), w - 56, bp, FONT_MEDIUM, th->muted);
    font_draw_ellipsis(f, r, l2, x + 28, kb_ty(y + (con ? 142 : 118), bp), w - 56, bp, FONT_MEDIUM, th->muted);
    int kw = con ? (w - 56 - 24) / 2 : 207, ky = con ? y + h - 28 - kh : y + 156;
    SDL_Color fg = kb_key(r, th, x + 28, ky, kw, kh, KEY_MOD, sel == 0);
    font_draw_center(f, r, "Cancel", x + 28 + kw / 2, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, fg);
    fg = kb_key(r, th, x + w - 28 - kw, ky, kw, kh, KEY_DNG, sel == 1);
    font_draw_center(f, r, "forget", x + w - 28 - kw / 2, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, fg);
}

/* One sheet row (auto-join / forget): modern focus_row + flat text, console kb_row. */
void net_sheet_row(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, const char *label,
                      const char *sub, int toggle, int danger, int focused) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), h = con ? PNL_ROW_H : 68, cy = y + h / 2, rx = x + w - (con ? 24 : 12);
    int lp = pn_label_px(), sp = pn_sub_px(), inv = kb_row_focused(focused);
    kb_list_row(r, th, x, y, w, h, focused);
    SDL_Color fg = danger && !inv ? th->danger_ink : kb_row_fg(th, focused);
    int tx = x + (con ? 24 : 12), tw = w - (tx - x) - 12 - (toggle >= 0 ? kb_toggle_w() + 16 : 0);
    if (!sub) { font_draw_ellipsis(f, r, label, tx, kb_ty(cy, lp), tw, lp, FONT_SEMIBOLD, fg); }
    else {
        int ly = con ? cy - sp * 6 / 10 - 2 : y + 24, sy = con ? cy + lp * 6 / 10 + 2 : y + 50;
        font_draw_ellipsis(f, r, label, tx, kb_ty(ly, lp), tw, lp, FONT_SEMIBOLD, fg);
        font_draw_ellipsis(f, r, sub, tx, kb_ty(sy, sp), tw, sp, FONT_MEDIUM, kb_row_muted(th, focused));
    }
    if (toggle >= 0) kb_toggle(r, th, rx - kb_toggle_w(), (con ? cy : y + 34) - kb_toggle_h() / 2, toggle);
}

/* "2 h 14 min" / "14 min" / "under a minute". */
static void dur_words(int s, char *o, size_t n) {
    if (s < 60) snprintf(o, n, "under a minute");
    else if (s < 3600) snprintf(o, n, "%d min", s / 60);
    else snprintf(o, n, "%d h %d min", s / 3600, s / 60 % 60);
}

/* Last unasked drop this boot: "11:31 · lost contact with the router" ("" = none). */
static void drop_words(const wifi_status_t *w, char *o, size_t n) {
    o[0] = '\0';
    if (!w->drop_at) return;
    time_t t = (time_t)w->drop_at;
    struct tm tm;
    char hm[16];
    localtime_r(&t, &tm);
    strftime(hm, sizeof(hm), prefs_get()->time_24h ? "%H:%M" : "%I:%M %p", &tm);
    snprintf(o, n, "%s" DOT "%s", hm[0] == '0' && !prefs_get()->time_24h ? hm + 1 : hm, w->drop[0] ? w->drop : "Dropped");
}

void wifi_sheet_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    wifi_row_t row;
    memset(&row, 0, sizeof(row));
    if (!wifi_find(g_name, &row)) { snprintf(row.name, sizeof(row.name), "%s", g_name); row.nk = WN_SAVED_OUT; }
    const wifi_status_t *w = net_wifi();
    char drop[96];
    int dlg = (g_net_panel == NP_FORGET), con = ui_console();
    int conn = (row.st == WS_CONNECTED), saved = sheet_saved();
    drop_words(w, drop, sizeof(drop));
    int extra = (conn && drop[0]) ? (con ? 44 : 40) : 0;   /* the "last drop" line */
    int sw = con ? 760 : SW, sx = (SCREEN_W - sw) / 2, sy = con ? 140 : SY, sh = (con ? 160 + 2 * PNL_PITCH + 24 + 30 : SH) + extra;
    int tp = con ? pn_title_px() : 24, bp = con ? pn_sub_px() : 18, vp = con ? pn_value_px() : 22;
    if (dlg) kb_focus_suppress(1);
    kb_panel(r, th, sx, sy, sw, sh);
    int rx = sx + sw - 28, bx = rx - KB_WIFI_W, hy = sy + (con ? 46 : 40);
    kb_wifi(r, th, bx, hy - KB_WIFI_H / 2, row.nk == WN_SAVED_OUT ? 0 : row.level, 0);
    if (row.secured) sprite_icon(r, ICON_LOCK, con ? 26 : 20, bx - (con ? 26 : 22), hy, th->muted);
    font_draw_ellipsis(f, r, row.name, sx + 28, kb_ty(hy, tp), sw - 56 - KB_WIFI_W - 44, tp, FONT_SEMIBOLD, th->text);

    char st[128], d[32] = "";
    if (conn && net_no_internet(w))
        snprintf(st, sizeof(st), "Connected" DOT "%s", !strcmp(w->inet, "no_gateway") ? "Router not answering" : "No internet");
    else if (conn) {
        if (w->since >= 0) dur_words(w->since, d, sizeof(d));
        snprintf(st, sizeof(st), "Connected" DOT "%s%s%s", net_signal_word(row.level), d[0] ? DOT : "", d);
    } else if (row.st == WS_RECONNECTING) snprintf(st, sizeof(st), "Reconnecting" DOT "%s", w->drop[0] ? w->drop : "Link lost");
    else if (row.st == WS_CONNECTING) snprintf(st, sizeof(st), "Joined" DOT "no device address yet");
    else snprintf(st, sizeof(st), "Saved" DOT "%s", row.nk == WN_SAVED_OUT ? "Not in range" : "In range");
    font_draw_ellipsis(f, r, st, sx + 28, kb_ty(sy + (con ? 86 : 76), bp), sw - 56, bp, FONT_MEDIUM, th->muted);

    int ay = sy + (con ? 170 : 160) + extra, fy = con ? ay + PNL_PITCH : sy + 240 + extra;
    if (conn) {
        int ay2 = sy + (con ? 128 : 122);
        font_draw(f, r, "Device address", sx + 28, kb_ty(ay2, bp), bp, FONT_MEDIUM, th->muted);
        if (w->ip[0]) font_draw_tnum_right(f, r, w->ip, rx, kb_ty(ay2, vp), vp, FONT_MEDIUM, th->text);
        else font_draw_right(f, r, "Getting one\xE2\x80\xA6", rx, kb_ty(ay2, vp), vp, FONT_MEDIUM, th->muted);
        if (extra) {
            int dy = ay2 + extra, lw = font_measure(f, "Last drop", bp, FONT_MEDIUM);
            font_draw(f, r, "Last drop", sx + 28, kb_ty(dy, bp), bp, FONT_MEDIUM, th->muted);
            int vw = sw - 56 - lw - 24, tw = font_measure(f, drop, vp, FONT_MEDIUM);
            font_draw_ellipsis(f, r, drop, rx - (tw < vw ? tw : vw), kb_ty(dy, vp), vw, vp, FONT_MEDIUM, th->text);
        }
    }
    int rx0 = con ? sx + 16 : sx + 16, rw = sw - 32;
    if (saved) net_sheet_row(ctx, r, rx0, ay, rw, "Auto-join", "Join this network whenever it's in range", autojoin_now(&row), 0, g_row == 0);
    net_sheet_row(ctx, r, rx0, fy, rw, "Forget this network", NULL, -1, 1, g_row == 1);
    if (dlg) {
        kb_focus_suppress(0);
        char t[96];
        snprintf(t, sizeof(t), "Forget \"%s\"?", g_name);
        net_confirm_draw(ctx, r, t, saved ? "PocketOS will stop joining this network." : "PocketOS will leave this network.",
                         "You'll need the password to join it again.", g_dlg);
    }
}
