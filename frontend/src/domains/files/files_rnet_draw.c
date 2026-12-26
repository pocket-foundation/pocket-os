/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files -> network drawing: the saved servers + "find on this network" + "add
 * server" rows (Console UI: 100 px rows with an icon tile; Modern UI: flat
 * Keybed rows), the nearby list and its states (files_rnet_disc.c), the Wi-Fi
 * gate and the states of a remote folder (connecting, can't connect, empty). */
#include "domains/files/files_priv.h"
#include "domains/files/files_netfs.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/types.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>

#define MX 32
#define ROW_W (SCREEN_W - 2 * MX)

static void sub_of(const nf_server_t *s, char *o, size_t c) {
    const char *sep = s->share[0] ? (s->share[0] == '/' ? "" : "/") : "";
    snprintf(o, c, "%s \xC2\xB7 %s%s%s%s%s", s->proto, s->host, sep, s->share,
             s->user[0] ? " \xC2\xB7 " : "", s->user[0] ? s->user : "");
}

/* An empty state with up to two keys under it; `foc` is the focused key. */
static void gate2(app_ctx_t *ctx, SDL_Renderer *r, int y, const empty_state_t *es, const char *k1, const char *k2, int foc) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int kh = m->console ? m->key_h : 56, kp = m->console ? m->primary_px - 4 : 20;
    int ky = m->console ? KB_CONTENT_H - 16 - kh : 592;
    empty_state_render(r, f, th, MX, y, ROW_W, (k1 ? ky - 32 - y : KB_CONTENT_H - 8 - y), es);
    if (!k1) return;
    int kw = m->console ? 300 : 260, gap = 24, nk = k2 ? 2 : 1;
    int x = SCREEN_W / 2 - (nk * kw + (nk - 1) * gap) / 2;
    for (int i = 0; i < nk; ++i, x += kw + gap) {
        SDL_Color lg = kb_key(r, th, x, ky, kw, kh, i == 0 ? KEY_PRI : KEY_MOD, i == foc);
        font_draw_center(f, r, i ? k2 : k1, x + kw / 2, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, lg);
    }
}

static void gate(app_ctx_t *ctx, SDL_Renderer *r, int y, const empty_state_t *es, const char *key) {
    gate2(ctx, r, y, es, key, NULL, 0);
}

static int list_y0(void) { const ui_metrics_t *m = ui_m(); return m->console ? KB_TABS_Y + m->tabs_h + 16 : 142; }

/* One list row: icon, title, sub line. */
static void row(app_ctx_t *ctx, SDL_Renderer *r, int y, int foc, int icon, const char *title, const char *sub) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int c = m->console, rh = c ? m->row_h : 76, cy = y + rh / 2;
    int tx = c ? MX + m->row_pad + m->icon_tile + 20 : MX + 84, tw = MX + ROW_W - (c ? m->row_pad : 24) - tx;
    int pp = c ? m->primary_px : 22, sp = c ? m->secondary_px : 16;
    kb_list_row(r, th, MX, y, ROW_W, rh, foc);
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    if (c) fs_tile(r, th, MX + m->row_pad, cy, icon, foc, fg);
    else sprite_icon(r, icon, 30, MX + 44, cy, fg);
    font_draw_ellipsis(f, r, title, tx, kb_ty(cy - rh * 15 / 100, pp), tw, pp, FONT_SEMIBOLD, fg);
    font_draw_ellipsis(f, r, sub, tx, kb_ty(cy + rh * 18 / 100, sp), tw, sp, FONT_MEDIUM, mu);
}

static void footnote(app_ctx_t *ctx, SDL_Renderer *r, const char *note) {
    const ui_metrics_t *m = ui_m();
    int c = m->console, fh = c ? m->meta_px + 24 : 40, mp = ui_meta_px();
    font_draw_ellipsis(app_font(ctx), r, note, MX + 8, kb_ty(KB_CONTENT_H - 8 - fh / 2, mp), ROW_W - 16, mp, FONT_MEDIUM, app_theme(ctx)->muted);
}

/* A host with smb and ftp: a small panel with one key each. */
static void ask_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    pm_t P = fs_pm();
    int fi, si = fs_disc_row(fs_dc_ask, &fi);
    if (si < 0) return;
    const nf_found_t *h = &fs_dc_list[si];
    int pw = P.c ? 720 : 600, kh = P.c ? P.kh : 56, ph = P.c ? 200 + kh : 220, px = (SCREEN_W - pw) / 2;
    int py = (KB_CONTENT_H + TOPBAR_H - ph) / 2, x = px + P.pad, iw = pw - 2 * P.pad;
    kb_veil(r, th, 0, TOPBAR_H, SCREEN_W, KB_CONTENT_H - TOPBAR_H);
    kb_panel(r, th, px, py, pw, ph);
    char t[96];
    snprintf(t, sizeof(t), "Open %s with", fi >= 0 && !strcmp(h->name, h->ip) ? fs_dc_list[fi].name : h->name);
    font_draw_ellipsis(f, r, t, x, kb_ty(py + (P.c ? 48 : 42), P.t), iw, P.t, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(f, r, "It shares files both ways: pick one.", x, kb_ty(py + (P.c ? 96 : 84), P.s), iw, P.s,
                       FONT_MEDIUM, th->muted);
    static const kb_btn_t k[2] = {{"SMB", KEY_PRI, 0}, {"FTP", KEY_ALPHA, 0}};
    kb_buttons_fill(r, f, th, x, py + ph - P.pad - kh, iw, kh, P.p, k, 2, fs_dc_ask_key);
}

void fs_disc_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const ui_metrics_t *m = ui_m();
    int c = m->console, y0 = list_y0();
    if (fs_dc_state == DISC_FAIL) {
        empty_state_t es = {PH_WIFI, "The search didn't work", fs_dc_why, NULL, NULL};
        gate(ctx, r, y0, &es, "Try again");
        return;
    }
    if (fs_dc_nrows == 0) {
        if (fs_dc_state == DISC_SEARCH) {
            empty_state_t es = {PH_SEARCH, "Searching this network\xE2\x80\xA6",
                                "Looking for computers and NAS boxes that share files.\nThis takes a few seconds.", NULL, NULL};
            gate(ctx, r, y0, &es, NULL);
        } else {
            empty_state_t es = {PH_SEARCH, "No servers found",
                                "Some computers don't announce themselves.\n"
                                "Windows: turn on network discovery. Mac: turn on file sharing.\n"
                                "You can still add a server by its address.", NULL, NULL};
            gate2(ctx, r, y0, &es, "Search again", "Add by address", fs_dc_key);
        }
        return;
    }
    char st[64];
    if (fs_dc_state == DISC_SEARCH) snprintf(st, sizeof(st), "Searching\xE2\x80\xA6 %d found", fs_dc_nrows);
    else snprintf(st, sizeof(st), "%d found", fs_dc_nrows);
    int sp = ui_value_px(), sh = sp + 20;
    font_draw(app_font(ctx), r, st, MX + 8, kb_ty(y0 + sh / 2 - 4, sp), sp, FONT_SEMIBOLD, app_theme(ctx)->muted);
    y0 += sh;
    int n = fs_disc_rows(), rh = c ? m->row_h : 76, gap = c ? m->row_gap : 8, fh = c ? m->meta_px + 24 : 40;
    int vis = ui_rows_fit(KB_CONTENT_H - 8 - fh - y0, rh, gap);
    static int first;
    ui_scroll_follow(&first, fs_dc_sel, vis, n);
    if (fs_dc_ask >= 0) kb_focus_suppress(1);   /* the smb / ftp panel is on top */
    for (int i = first, k = 0; i < n && k < vis; ++i, ++k) {
        int y = y0 + k * (rh + gap), foc = (i == fs_dc_sel);
        if (i >= fs_dc_nrows) { row(ctx, r, y, foc, ICON_SEARCH, "Search again", "Searches for a few seconds"); continue; }
        int fi, si = fs_disc_row(i, &fi);
        const nf_found_t *f = &fs_dc_list[si], *g = fi >= 0 ? &fs_dc_list[fi] : NULL;
        char sub[160], port[16] = "", protos[16];
        int def = !strcmp(f->proto, "ftp") ? 21 : 445;
        if (!g && f->port && f->port != def) snprintf(port, sizeof(port), ":%d", f->port);
        int saved = fs_disc_saved(f) >= 0 || (g && fs_disc_saved(g) >= 0);
        if (g) snprintf(protos, sizeof(protos), "SMB \xC2\xB7 FTP"); else snprintf(protos, sizeof(protos), "%s", f->proto);
        snprintf(sub, sizeof(sub), "%s \xC2\xB7 %s%s%s%s%s", protos, f->ip, port,
                 f->kind[0] ? " \xC2\xB7 " : "", f->kind, saved ? " \xC2\xB7 saved" : "");
        /* a name the host announced, from either protocol */
        row(ctx, r, y, foc, ICON_GLOBE, g && !strcmp(f->name, f->ip) ? g->name : f->name, sub);
    }
    footnote(ctx, r, "Not listed? Go back and add it by its address");
    if (fs_dc_ask >= 0) { kb_focus_suppress(0); ask_render(ctx, r); }
}

void fs_rnet_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const ui_metrics_t *m = ui_m();
    int c = m->console, y0 = list_y0();
    if (!nf_bin()) {
        empty_state_t es = {PH_HARD_DRIVE, "Network places aren't in this build",
                            "This build has no pocket-netfs helper.", NULL, NULL};
        gate(ctx, r, y0, &es, NULL);
        return;
    }
    if (!fs_rn_wifi_ok()) {
        empty_state_t es = {PH_WIFI, "Wi-Fi is off",
                            "Turn on Wi-Fi to open SMB and FTP servers on your network.\n"
                            "Files only connects when you pick a server.", NULL, NULL};
        gate(ctx, r, y0, &es, "Turn on Wi-Fi");
        return;
    }
    if (fs_disc_on()) { fs_disc_render(ctx, r); return; }
    int n = fs_rn_n + 2, rh = c ? m->row_h : 76, gap = c ? m->row_gap : 8, pitch = rh + gap;
    int fh = c ? m->meta_px + 24 : 40;
    int vis = ui_rows_fit(KB_CONTENT_H - 8 - fh - y0, rh, gap);
    static int first;
    ui_scroll_follow(&first, fs_rn_sel, vis, n);
    for (int i = first, k = 0; i < n && k < vis; ++i, ++k) {
        int y = y0 + k * pitch, foc = (i == fs_rn_sel);
        char sub[400];
        if (i == fs_rn_n) row(ctx, r, y, foc, ICON_SEARCH, "Find on this network\xE2\x80\xA6", "Searches for a few seconds");
        else if (i > fs_rn_n) row(ctx, r, y, foc, ICON_PLUS, "Add server\xE2\x80\xA6", "SMB (Windows, Mac, NAS) or FTP");
        else { sub_of(&fs_rn_list[i], sub, sizeof(sub)); row(ctx, r, y, foc, ICON_GLOBE, fs_rn_list[i].name, sub); }
    }
    footnote(ctx, r, fs_rn_n == 0 ? "No servers yet \xC2\xB7 find one or add your computer's shared folder"
                             : "Passwords are stored encrypted for this handheld");
}

void fs_rnet_render_empty(app_ctx_t *ctx, SDL_Renderer *r, int y) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    char title[128];
    empty_state_t es = {PH_FOLDER, "This folder is empty", "Nothing here on the server.", NULL, "[B] Up"};
    if (fs_rnet_loading()) {
        if (!strcmp(fs_cwd, "/")) snprintf(title, sizeof(title), "Connecting to %s\xE2\x80\xA6", fs_drive_name);
        else snprintf(title, sizeof(title), "Loading\xE2\x80\xA6");
        es = (empty_state_t){PH_WIFI, title, "This can take a few seconds.", NULL, "[B] Back"};
    } else if (fs_rnet_error()) {
        snprintf(title, sizeof(title), !strcmp(fs_cwd, "/") ? "Can't connect to %s" : "Can't open this folder", fs_drive_name);
        es = (empty_state_t){PH_WIFI, title, fs_rnet_error(), NULL, "[A] Retry   [B] Back"};
    }
    empty_state_render(r, f, th, MX, y, ROW_W, KB_CONTENT_H - y - 8, &es);
}
