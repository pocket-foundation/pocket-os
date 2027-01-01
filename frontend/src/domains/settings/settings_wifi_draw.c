/* SPDX-License-Identifier: AGPL-3.0-only */
/* Wi-Fi panel rendering (docs/ux/network-settings.md §4.2, §4.3). */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_net_priv.h"
#include "core/dkit.h"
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
#define ROW_H 68
#define PITCH 76
#define VISIBLE 6
#define LIST_Y (PY + 70)
#define DOT " \xC2\xB7 "
#define ELLIPSIS "\xE2\x80\xA6"

static const char *fail_text(const char *why) {
    if (!strcmp(why, "wrong_password")) return "Wrong password";
    if (!strcmp(why, "no_address")) return "No device address";
    return "Couldn't connect";
}

static void sub_line(const wifi_row_t *r, char *out, size_t n, int *err) {
    const char *word = net_signal_word(r->level);
    *err = 0;
    if (r->st == WS_CONNECTING) snprintf(out, n, "Connecting" ELLIPSIS);
    else if (r->st == WS_RECONNECTING) snprintf(out, n, "Reconnecting" ELLIPSIS);
    else if (r->fail) { snprintf(out, n, "%s", fail_text(r->fail)); *err = 1; }
    else if (r->st == WS_CONNECTED && net_no_internet(net_wifi())) snprintf(out, n, "Connected" DOT "no internet");
    else if (r->st == WS_CONNECTED) snprintf(out, n, "Connected" DOT "%s", word);
    else if (r->nk == WN_SAVED_OUT) snprintf(out, n, "Saved" DOT "not in range");
    else if (r->saved && !r->autojoin) snprintf(out, n, "Saved" DOT "won't connect automatically");
    else if (r->saved) snprintf(out, n, "Saved" DOT "%s", word);
    else if (r->unsupported) snprintf(out, n, "Not supported");
    else if (!r->secured) snprintf(out, n, "%s" DOT "no password", word);
    else snprintf(out, n, "%s", word);
}

/* ---- console ui: full panel box, 84 px rows with an icon tile (docs/ux/console-ui.md) ---- */
static int c_vis(void) { return ui_rows_fit(PNL_H - PNL_HEAD - 16, PNL_ROW_H, PNL_PITCH - PNL_ROW_H); }

/* Icon tile at the row's left: surface_2, inv_fg on a focused row. Returns the text x. */
static int c_tile(SDL_Renderer *r, const theme_t *th, int x, int cy, int focused) {
    int t = ui_m()->icon_tile;
    if (ui_dots()) return x + t + 12;
    draw_rrect(r, x, cy - t / 2, t, t, 16, kb_row_focused(focused) ? th->inv_fg : th->surface_2);
    return x + t + 20;
}

static void net_row_c(app_ctx_t *ctx, SDL_Renderer *r, const wifi_row_t *row, int ry, int focused) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int in = ui_dots() ? 12 : 16, x = PNL_X + in, w = PNL_W - 2 * in, h = PNL_ROW_H, cy = ry + h / 2, rx = x + w - (ui_dots() ? 18 : 24);
    int lp = pn_label_px(), sp = pn_sub_px(), vp = pn_value_px(), t = ui_m()->icon_tile;
    int inv = kb_row_focused(focused);
    SDL_Color fg = kb_row_fg(th, focused), mu = kb_row_muted(th, focused);
    SDL_Color glyph = ui_dots() ? fg : inv ? th->inv_fill : th->text;
    if (ui_dots()) settings_dots_plate(r, th, x, ry, w, h, focused);
    else kb_row(r, th, x, ry, w, h, focused);
    int tx = c_tile(r, th, x + 12, cy, focused), ly = cy - sp * 6 / 10 - 2, sy = cy + lp * 6 / 10 + 2;
    if (row->kind == WR_SWITCH) {
        int pend = wifi_toggle_pending(), on = net_radio_to(1);
        int tw = kb_toggle_w(), th_ = kb_toggle_h();
        sprite_icon(r, ICON_WIFI, ui_m()->icon_px, x + 12 + t / 2, cy, glyph);
        font_draw(f, r, "Wi-Fi", tx, kb_ty(cy, lp), lp, FONT_SEMIBOLD, fg);
        if (ui_dots() && !pend) { settings_dots_switch(ctx, r, MV_M_WIFI, on, rx, cy, focused); return; }
        kb_toggle(r, th, rx - tw, cy - th_ / 2, on);
        const char *v = pend ? (on ? "Turning on" ELLIPSIS : "Turning off" ELLIPSIS) : (on ? "On" : "Off");
        font_draw_right(f, r, v, rx - tw - 14, kb_ty(cy, vp), vp, FONT_MEDIUM, fg);
        return;
    }
    if (row->kind == WR_ADD) {
        sprite_icon(r, ICON_PLUS, ui_m()->icon_px, x + 12 + t / 2, cy, glyph);
        font_draw_ellipsis(f, r, "Add network", tx, kb_ty(ly, lp), rx - tx, lp, FONT_SEMIBOLD, fg);
        font_draw_ellipsis(f, r, "For a network that hides its name", tx, kb_ty(sy, sp), rx - tx, sp, FONT_MEDIUM, mu);
        return;
    }
    char sub[96];
    int err;
    sub_line(row, sub, sizeof(sub), &err);
    int lvl = row->level;
    if (row->st == WS_CONNECTING || row->st == WS_RECONNECTING) lvl = 1 + (int)((SDL_GetTicks() / 250u) % 4u);
    if (row->nk == WN_SAVED_OUT) lvl = 0;
    /* kb_wifi lights arcs in `text`: readable on surface_2 and on the inverse tile (inv_fg) alike. */
    if (inv && ui_dots()) draw_rrect(r, x + 12, cy - 24, t, 48, 12, th->inv_fg);
    kb_wifi(r, th, x + 12 + (t - KB_WIFI_W) / 2, cy - KB_WIFI_H / 2, lvl, 0);
    int lw = 0;
    if (row->secured) { sprite_icon(r, ICON_LOCK, 26, rx - 13, cy, mu); lw = 26 + 16; }
    font_draw_ellipsis(f, r, row->name, tx, kb_ty(ly, lp), rx - lw - tx, lp, FONT_SEMIBOLD, fg);
    font_draw_ellipsis(f, r, sub, tx, kb_ty(sy, sp), rx - lw - tx, sp, FONT_MEDIUM, err && !inv ? th->danger_ink : mu);
}

static void centre_msg(app_ctx_t *ctx, SDL_Renderer *r, int y, const char *big, const char *small);
static int g_first;   /* first visible row (edge scrolling); the panel opens at row 0 */

static void draw_list_c(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int tp = pn_title_px();
    if (ui_dots()) settings_dots_page(ctx, r, "Wi-Fi", NULL);
    else kb_panel(r, th, PNL_X, PNL_Y, PNL_W, PNL_H);
    if (!ui_dots()) font_draw(f, r, "Wi-Fi", PNL_X + 28, kb_ty(PNL_Y + 50, tp), tp, FONT_SEMIBOLD, th->text);
    const wifi_row_t *rows;
    int sel, n = wifi_rows(&rows, &sel), vis = c_vis();
    const wifi_status_t *w = net_wifi();
    if (n == 0) { centre_msg(ctx, r, PNL_Y + PNL_H / 2, "Wi-Fi isn't available on this device.", NULL); return; }
    ui_scroll_follow(&g_first, sel, vis, n);
    int first = g_first;
    for (int i = first; i < n && i < first + vis; ++i)
        net_row_c(ctx, r, &rows[i], PNL_LIST_Y + (i - first) * PNL_PITCH, i == sel);
    int nets = 0;
    for (int i = 0; i < n; ++i) nets += rows[i].kind == WR_NET;
    int shown = n < vis ? n : vis, my = PNL_LIST_Y + shown * PNL_PITCH + 60;
    if (my > PNL_Y + PNL_H - 80) return;   /* the list fills the panel: no message room needed */
    if (wifi_toggle_pending() && net_radio_to(1)) centre_msg(ctx, r, my, "Looking for networks" ELLIPSIS, NULL);
    else if (ui_dots() && !w->enabled && w->known) {
        const dk_t k = {r, f, th};
        int y = PNL_LIST_Y + shown * PNL_PITCH + 6;
        dk_empty(&k, (SDL_Rect){6, y, 1012, DK_BOT - 6 - y}, "wifi", "Wi-Fi is off", "Turn it on to see networks.");
    }
    else if (!w->enabled && w->known) centre_msg(ctx, r, my, "Wi-Fi is off", "Turn it on to see networks.");
    else if (nets == 0 && !net_scan_seen()) centre_msg(ctx, r, my, "Looking for networks" ELLIPSIS, NULL);
    else if (nets == 0) centre_msg(ctx, r, my, "No networks found", "Move closer to your router, then press X.");
}

static void net_row(app_ctx_t *ctx, SDL_Renderer *r, const wifi_row_t *row, int ry, int focused) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int cy = ry + ROW_H / 2, rx = PX + PW - 42;
    if (focused) kb_focus_row(r, th, PX + 20, ry, PW - 40, ROW_H);
    if (row->kind == WR_SWITCH) {
        int pend = wifi_toggle_pending(), on = net_radio_to(1);
        font_draw(f, r, "Wi-Fi", PX + 42, kb_ty(cy, 22), 22, FONT_SEMIBOLD, kb_row_fg(th, focused));
        kb_toggle(r, th, rx - KB_TOGGLE_W, cy - KB_TOGGLE_H / 2, on);
        const char *v = pend ? (on ? "Turning on" ELLIPSIS : "Turning off" ELLIPSIS) : (on ? "On" : "Off");
        font_draw_right(f, r, v, rx - KB_TOGGLE_W - 14, kb_ty(cy, 18), 18, FONT_MEDIUM, kb_row_fg(th, focused));
        return;
    }
    if (row->kind == WR_ADD) {
        font_draw(f, r, "Add network", PX + 42, kb_ty(ry + 24, 22), 22, FONT_SEMIBOLD, kb_row_fg(th, focused));
        font_draw(f, r, "For a network that hides its name", PX + 42, kb_ty(ry + 50, 16), 16, FONT_MEDIUM, kb_row_muted(th, focused));
        return;
    }
    char sub[96];
    int err;
    sub_line(row, sub, sizeof(sub), &err);
    int tw = PW - 42 - 42 - KB_WIFI_W - 44;
    font_draw_ellipsis(f, r, row->name, PX + 42, kb_ty(ry + 24, 22), tw, 22, FONT_SEMIBOLD, kb_row_fg(th, focused));
    font_draw_ellipsis(f, r, sub, PX + 42, kb_ty(ry + 50, 16), tw, 16, FONT_MEDIUM, err && !kb_row_focused(focused) ? th->danger_ink : kb_row_muted(th, focused));
    int lvl = row->level;
    if (row->st == WS_CONNECTING || row->st == WS_RECONNECTING) lvl = 1 + (int)((SDL_GetTicks() / 250u) % 4u);   /* list row only */
    if (row->nk == WN_SAVED_OUT) lvl = 0;
    int bx = rx - KB_WIFI_W;
    kb_wifi(r, th, bx, cy - KB_WIFI_H / 2, lvl, 0);
    if (row->secured) sprite_icon(r, ICON_LOCK, 20, bx - 12 - 10, cy, kb_row_muted(th, focused));
}

static void centre_msg(app_ctx_t *ctx, SDL_Renderer *r, int y, const char *big, const char *small) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int bp = ui_console() ? pn_value_px() : 22, sp = ui_console() ? pn_sub_px() : 18;
    font_draw_center(f, r, big, PX + PW / 2, kb_ty(y, bp), bp, FONT_MEDIUM, th->muted);
    if (small) font_draw_center(f, r, small, PX + PW / 2, kb_ty(y + (ui_console() ? 40 : 34), sp), sp, FONT_MEDIUM, th->muted);
}

static void draw_list(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    kb_panel(r, th, PX, PY, PW, PH);
    font_draw(f, r, "Wi-Fi", PX + 28, kb_ty(PY + 36, 24), 24, FONT_SEMIBOLD, th->text);
    const wifi_row_t *rows;
    int sel, n = wifi_rows(&rows, &sel);
    const wifi_status_t *w = net_wifi();
    if (n == 0) { centre_msg(ctx, r, PY + 278, "Wi-Fi isn't available on this device.", NULL); return; }
    ui_scroll_follow(&g_first, sel, VISIBLE, n);
    int first = g_first;
    for (int i = first; i < n && i < first + VISIBLE; ++i)
        net_row(ctx, r, &rows[i], LIST_Y + (i - first) * PITCH, i == sel);
    int nets = 0;
    for (int i = 0; i < n; ++i) nets += rows[i].kind == WR_NET;
    int my = LIST_Y + n * PITCH + 56;
    if (my < PY + 300) my = PY + 300;
    if (wifi_toggle_pending() && net_radio_to(1)) centre_msg(ctx, r, my, "Looking for networks" ELLIPSIS, NULL);
    else if (!w->enabled && w->known) centre_msg(ctx, r, my, "Wi-Fi is off", "Turn it on to see networks.");
    else if (nets == 0 && !net_scan_seen()) centre_msg(ctx, r, my, "Looking for networks" ELLIPSIS, NULL);
    else if (nets == 0) centre_msg(ctx, r, my, "No networks found", "Move closer to your router, then press X.");
}

void wifi_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    if (g_net_panel == NP_OSK) { osk_draw(ctx, r); return; }
    int over = (g_net_panel == NP_SHEET || g_net_panel == NP_FORGET);
    if (over) kb_focus_suppress(1);
    if (ui_console()) draw_list_c(ctx, r);
    else draw_list(ctx, r);
    if (over) { kb_focus_suppress(0); wifi_sheet_draw(ctx, r); }
}
