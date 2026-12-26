/* SPDX-License-Identifier: AGPL-3.0-only */
/* USB debugging panel rendering, diagnostics pages and the top-bar USB glyph.
 * State/actions live in settings_usb.c; shared layout tokens in settings_ui.h. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_usb.h"
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/settings_ui.h"
#include "core/draw.h"
#include "core/font.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define ELLIPSIS "\xE2\x80\xA6"
#define USB_W 24

void settings_usb_usb_glyph(SDL_Renderer *r, int cx, int cy, int size, SDL_Color c) {
    int h = size / 2;
    int top = cy - h + 2, bot = cy + h - 1;
    int stem_w = size >= 20 ? 2 : 1;
    int x = cx - stem_w / 2;
    /* stem, bottom disc, top arrow head */
    draw_rect(r, x, top + h / 4, stem_w, bot - top - h / 4 - 2, c);
    draw_disc(r, cx, bot - 2, size / 5, c);
    draw_tri(r, (float)(cx - size / 5), (float)(top + h / 3),
             (float)(cx + size / 5), (float)(top + h / 3), (float)cx, (float)top, c);
    /* left branch ends in a square, right branch in a circle */
    int mid = cy + 1;
    int lx = cx - size * 3 / 10, ly = mid - h / 3;
    draw_rect(r, lx, mid - stem_w / 2, cx - lx - stem_w / 2, stem_w, c);
    draw_rect(r, lx - stem_w / 2, ly, stem_w, mid - ly, c);
    int square = size / 6;
    if (square < 3) square = 3;
    draw_rect(r, lx - square / 2, ly - square / 2, square, square, c);
    int rx = cx + size * 3 / 10, ry = mid + h / 3;
    draw_rect(r, cx + stem_w / 2, mid - stem_w / 2, rx - cx, stem_w, c);
    draw_rect(r, rx - stem_w / 2, mid, stem_w, ry - mid, c);
    draw_disc(r, rx, ry + 1, size / 5, c);
}

int settings_usb_topbar(const app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th,
                        int rx, int mid) {
    (void)ctx;
    const usb_debug_status_t *st = settings_usb_status();
    if (st->state == USB_ST_DISABLED || !st->enabled) return 0;
    SDL_Color c = th->text;
    if (st->state == USB_ST_WAITING) c = th->muted;
    else if (st->state == USB_ST_ERROR) c = th->danger_ink;
    settings_usb_usb_glyph(r, rx - USB_W / 2, mid, 22, c);
    if (st->state == USB_ST_READY) draw_disc(r, rx - 2, mid - 10, 7, th->accent);
    return USB_W + 14;
}

static void state_colors(const theme_t *th, int state, SDL_Color *dot, SDL_Color *ink) {
    *dot = th->muted;
    *ink = th->text;
    if (state == USB_ST_READY) { *dot = th->accent; *ink = th->text; }
    else if (state == USB_ST_CONNECTED) { *dot = th->text; *ink = th->text; }
    else if (state == USB_ST_ERROR) { *dot = th->danger_ink; *ink = th->danger_ink; }
}

static void body_lines(const usb_debug_status_t *st, int *lines,
                       char *l1, size_t n1, char *l2, size_t n2) {
    l1[0] = l2[0] = '\0';
    *lines = 0;
    if (st->state == USB_ST_ERROR) {
        snprintf(l1, n1, "%s", st->error[0] ? st->error : "Remote login over USB couldn't start.");
        snprintf(l2, n2, "%s", st->hint[0] ? st->hint : "Turn it off and on again, or restart the handheld.");
        *lines = 1;
    } else if (st->state == USB_ST_DISABLED) {
        snprintf(l1, n1, "SSH over the USB-C cable, without Wi-Fi.");
        snprintf(l2, n2, "Turn on to connect from a computer.");
        *lines = 1;
    } else if (st->state == USB_ST_WAITING) {
        if (st->cable_online) snprintf(l1, n1, "Waiting for the computer to recognise the handheld.");
        else snprintf(l1, n1, "Connect the USB-C cable to your computer.");
        snprintf(l2, n2, "SSH starts automatically; Wi-Fi isn't needed.");
        *lines = 1;
    } else if (st->state == USB_ST_CONNECTED) {
        snprintf(l1, n1, "The USB network is connected.");
        snprintf(l2, n2, "Starting the SSH server" ELLIPSIS);
        *lines = 1;
    } else if (st->state == USB_ST_READY) {
        snprintf(l1, n1, "SSH is ready over USB.");
        snprintf(l2, n2, "Wi-Fi isn't needed.");
        *lines = 1;
    }
}

static void info_row(const app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w,
                     const char *label, const char *value, int strong) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int lp = ui_console() ? 20 : 18, vp = ui_console() ? 22 : 20;
    font_draw(f, r, label, x, kb_ty(y, lp), lp, FONT_MEDIUM, th->muted);
    if (strong) font_draw_tnum_right(f, r, value, x + w, kb_ty(y, vp), vp, FONT_SEMIBOLD, th->text);
    else font_draw_ellipsis(f, r, value, x + w - 430, kb_ty(y, vp), 430, vp, FONT_SEMIBOLD, th->text);
}

static void draw_main(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const usb_debug_status_t *st = settings_usb_status();
    int pend = settings_usb_toggle_pending();
    int sel = settings_usb_sel();
    char note[32], sub[64];
    snprintf(note, sizeof(note), "%s", pend ? (pend > 0 ? "Starting" ELLIPSIS : "Stopping" ELLIPSIS)
                                            : settings_usb_state_label(st->state));
    if (pend > 0) snprintf(sub, sizeof(sub), "Starting" ELLIPSIS);
    else if (pend < 0) snprintf(sub, sizeof(sub), "Stopping" ELLIPSIS);
    else snprintf(sub, sizeof(sub), "%s", settings_usb_state_label(st->state));
    ctrl_panel(ctx, r, "Remote login over USB", note);

    int on = pend ? (pend > 0) : st->enabled;
    ctrl_row_t r0 = {"Remote login over USB", sub, NULL, 1, on, 0};
    ctrl_row_t r1 = {"Diagnostics", "Check the USB network, DHCP and SSH server", "Run checks", 2, 0, 0};
    ctrl_row_h(ctx, r, PNL_LIST_Y, PNL_ROW_H, &r0, sel == 0);
    ctrl_row_h(ctx, r, PNL_LIST_Y + PNL_PITCH, PNL_ROW_H, &r1, sel == 1);

    int cy = PNL_LIST_Y + 2 * PNL_PITCH + (ui_console() ? 10 : 16);
    int ch = PNL_Y + PNL_H - 18 - cy;
    int x = PNL_X + 24, w = PNL_W - 48;
    draw_rrect(r, x, cy, w, ch, ui_console() ? 26 : KB_R_PANEL, th->surface);
    int pad = ui_console() ? 28 : 24;
    int ix = x + pad, iw = w - 2 * pad;
    SDL_Color dot, ink;
    state_colors(th, st->state, &dot, &ink);
    draw_disc(r, ix + 7, cy + 42, 14, dot);
    char title[64];
    snprintf(title, sizeof(title), "%s", settings_usb_state_label(st->state));
    font_draw_ellipsis(f, r, title, ix + 24, kb_ty(cy + 42, ui_console() ? 28 : 26),
                       iw - 24, ui_console() ? 28 : 26, FONT_SEMIBOLD, ink);
    char l1[200], l2[224];
    int lines = 0;
    body_lines(st, &lines, l1, sizeof(l1), l2, sizeof(l2));
    int bp = ui_console() ? 22 : 18, lh = ui_console() ? 30 : 24;
    int ly = cy + 80;
    if (lines) {
        font_draw_ellipsis(f, r, l1, ix, kb_ty(ly, bp), iw, bp, FONT_MEDIUM, th->text);
        font_draw_ellipsis(f, r, l2, ix, kb_ty(ly + lh, bp), iw, bp, FONT_MEDIUM, th->muted);
    }
    int iy = ly + lh * 2 + (ui_console() ? 20 : 16);
    int step = ui_console() ? 38 : 34;
    if (st->enabled) {
        info_row(ctx, r, ix, iy, iw, "Device address", st->ip, 1);
        info_row(ctx, r, ix, iy + step, iw, "Computer address", st->host_ip, 1);
        char cmd[80];
        snprintf(cmd, sizeof(cmd), "ssh root@%s", st->ip);
        info_row(ctx, r, ix, iy + step * 2, iw, "Connect with", cmd, 0);
        info_row(ctx, r, ix, iy + step * 3, iw, "Password", settings_net_ssh_pass()[0] ? settings_net_ssh_pass() : ELLIPSIS, 0);
    } else {
        font_draw(f, r, "No network or SSH listener while off.", ix, kb_ty(iy, ui_console() ? 22 : 18),
                  ui_console() ? 22 : 18, FONT_MEDIUM, th->muted);
    }
    if (st->enabled && st->state == USB_ST_READY && st->ssh_listening[0] &&
        iy + step * 3 + 22 < cy + ch - (ui_console() ? 30 : 22)) {
        int fy = cy + ch - (ui_console() ? 28 : 24);
        char line[96];
        snprintf(line, sizeof(line), "Listening on %s", st->ssh_listening);
        font_draw_ellipsis(f, r, line, ix, kb_ty(fy, 16), iw, 16, FONT_MEDIUM, th->muted);
    }
}

static const char *check_name(const char *key) {
    if (!strcmp(key, "controller")) return "USB controller";
    if (!strcmp(key, "kernel")) return "Kernel support";
    if (!strcmp(key, "gadget")) return "USB gadget";
    if (!strcmp(key, "network")) return "Network interface";
    if (!strcmp(key, "ip")) return "Device address";
    if (!strcmp(key, "dhcp")) return "DHCP server";
    if (!strcmp(key, "ssh_service")) return "SSH server";
    if (!strcmp(key, "ssh_socket")) return "SSH listener";
    if (!strcmp(key, "host")) return "Computer connection";
    return key;
}

static const char *info_key_label(const char *key) {
    if (!strcmp(key, "mode")) return "Mode";
    if (!strcmp(key, "interface")) return "Interface";
    if (!strcmp(key, "controller")) return "Controller";
    if (!strcmp(key, "udc_state")) return "Controller state";
    if (!strcmp(key, "cable")) return "Cable";
    if (!strcmp(key, "kernel_support")) return "Kernel support";
    if (!strcmp(key, "gadget")) return "USB gadget";
    if (!strcmp(key, "ip")) return "Device address";
    if (!strcmp(key, "dhcp")) return "DHCP server";
    if (!strcmp(key, "ssh")) return "SSH server";
    if (!strcmp(key, "listening")) return "SSH listener";
    if (!strcmp(key, "last_error")) return "Last error";
    if (!strcmp(key, "event")) return "Last event";
    if (!strcmp(key, "status_file")) return "Status file";
    if (!strcmp(key, "log")) return "Log file";
    return key;
}

static void draw_checks(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int n = 0;
    const usb_diag_check_t *cks = settings_usb_checks(&n);
    int x = PNL_X + 24, w = PNL_W - 48, y0 = PNL_LIST_Y, h = PNL_Y + PNL_H - 18 - y0;
    draw_rrect(r, x, y0, w, h, ui_console() ? 26 : KB_R_PANEL, th->surface);
    if (!n) {
        font_draw_center(f, r, "No checks returned yet", x + w / 2, kb_ty(y0 + h / 2, 20), 20,
                         FONT_MEDIUM, th->muted);
        return;
    }
    int avail = h - 20;
    int rh = avail / n;
    if (rh > 62) rh = 62;
    if (rh < 34) rh = 34;
    int px = x + 22, pw = w - 44;
    for (int i = 0; i < n; ++i) {
        int y = y0 + 10 + i * rh, cy = y + rh / 2;
        int fail = strcmp(cks[i].result, "pass") != 0;
        SDL_Color sc = fail ? th->danger_ink : th->muted;
        font_draw(f, r, check_name(cks[i].name), px, kb_ty(cy - 11, 20), 20, FONT_SEMIBOLD, th->text);
        if (cks[i].detail[0])
            font_draw_ellipsis(f, r, cks[i].detail, px, kb_ty(cy + 13, 16), pw - 90, 16,
                               FONT_MEDIUM, th->muted);
        font_draw_right(f, r, fail ? "Fail" : "Pass", px + pw, kb_ty(cy, 18), 18, FONT_SEMIBOLD, sc);
    }
}

static void draw_details(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int n = 0;
    const usb_diag_info_t *inf = settings_usb_infos(&n);
    int x = PNL_X + 24, w = PNL_W - 48, y0 = PNL_LIST_Y, h = PNL_Y + PNL_H - 18 - y0;
    draw_rrect(r, x, y0, w, h, ui_console() ? 26 : KB_R_PANEL, th->surface);
    if (!n) {
        font_draw_center(f, r, "No details returned yet", x + w / 2, kb_ty(y0 + h / 2, 20), 20,
                         FONT_MEDIUM, th->muted);
        return;
    }
    int cols = 2, gap = 24, pad = 22;
    int cw = (w - 2 * pad - gap) / cols, rows = (n + cols - 1) / cols;
    int rh = (h - 20) / (rows > 0 ? rows : 1);
    if (rh > 66) rh = 66;
    if (rh < 36) rh = 36;
    for (int i = 0; i < n; ++i) {
        int col = i / rows, row = i % rows;
        int ix = x + pad + col * (cw + gap), iy = y0 + 12 + row * rh;
        int cy = iy + rh / 2;
        font_draw_ellipsis(f, r, info_key_label(inf[i].key), ix, kb_ty(cy - 11, 16), cw, 16,
                           FONT_MEDIUM, th->muted);
        font_draw_ellipsis(f, r, inf[i].val, ix, kb_ty(cy + 11, 18), cw, 18, FONT_SEMIBOLD, th->text);
    }
}

static void draw_diag(app_ctx_t *ctx, SDL_Renderer *r) {
    char note[32];
    if (settings_usb_busy()) snprintf(note, sizeof(note), "Running" ELLIPSIS);
    else snprintf(note, sizeof(note), "%s", settings_usb_diag_details() ? "Advanced details" : "Checks");
    ctrl_panel(ctx, r, "USB diagnostics", note);
    if (settings_usb_diag_loading() && !settings_usb_diag_details() && settings_usb_busy()) {
        int n = 0;
        (void)settings_usb_checks(&n);
        if (n == 0) {
            const theme_t *th = app_theme(ctx);
            font_draw_center(app_font(ctx), r, "Running checks" ELLIPSIS, PNL_X + PNL_W / 2,
                             kb_ty(PNL_Y + PNL_H / 2, 22), 22, FONT_MEDIUM, th->muted);
            return;
        }
    }
    if (settings_usb_diag_details()) draw_details(ctx, r);
    else draw_checks(ctx, r);
}

void settings_usb_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!settings_usb_is_open()) return;
    if (settings_usb_view() == 1) { draw_diag(ctx, r); return; }
    draw_main(ctx, r);
}
