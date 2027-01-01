/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Servers in the new look: the saved ones, those found nearby, adding one, and a server that does not answer (files_dots.h). */
#include "domains/files/files_dots.h"
#include "domains/files/files_netfs.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/osk.h"
#include "core/ui.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define KEYS_H 76
#define KEYS_Y (DK_BOT - 6 - KEYS_H)

int fs_dots_net_none(void) { return fs_rn_n == 0 && nf_bin() && fs_rn_wifi_ok() && !fs_disc_on(); }

/* Tiles that are keys, side by side along the bottom; bad: that one is red. */
static void keys(const dk_t *k, const char *const *name, int n, int sel, int bad) {
    int w = (1012 - 12 * (n - 1)) / n, px = ui_px(22);
    for (int i = 0; i < n; ++i) {
        int x = 6 + i * (w + 12), on = kb_row_focused(i == sel), red = i == bad;
        draw_rrect(k->r, x, KEYS_Y, w, KEYS_H, DK_R, !on ? k->th->surface : red ? k->th->danger : k->th->inv_fill);
        SDL_Color c = !on ? (red ? k->th->danger_ink : k->th->text) : red ? k->th->danger_fg : k->th->inv_fg;
        int p = px;
        while (p > 16 && font_measure(k->f, name[i], p, FONT_SEMIBOLD) > w - 24) --p;
        font_draw_center(k->f, k->r, name[i], x + w / 2, kb_ty(KEYS_Y + KEYS_H / 2, p), p, FONT_SEMIBOLD, c);
    }
}

static void side(const dk_t *k, const char *art, const char *title, const char *text) {
    dk_tile(k, FD_TOP2);
    dk_art(k, art, 832, 256, 8.4f);
    dk_tile(k, FD_LOW2);
    int y = 462 + dk_title(k, title, 668, 462, 330, 40, 26, 2, k->th->text) + 12;
    dk_text(k, text, 668, y, 330, 19, (692 - y) / ui_px(26), FONT_MEDIUM, k->th->muted);
}

/* ---- saved servers ---- */

static void saved(const dk_t *k) {
    static int first;
    int n = fs_rn_n + 2, h = FD_ROW2, vis = ui_rows_fit(614, h, 4), at = fs_rn_sel;
    char sub[2][400], pr[8], note[32];
    snprintf(note, sizeof(note), "%d server%s", fs_rn_n, fs_rn_n == 1 ? "" : "s");
    dk_head(k, "Network", note);
    ui_scroll_follow(&first, at, vis, n);
    for (int i = first; i < n && i < first + vis; ++i) {
        SDL_Rect q = {FD_X, 84 + (i - first) * (h + 4), FD_W, h};
        dk_row_t w = {.go = 1};
        if (i < fs_rn_n) {
            const nf_server_t *s = &fs_rn_list[i];
            size_t j = 0;
            for (; s->proto[j] && j + 1 < sizeof(pr); ++j) pr[j] = (char)toupper((unsigned char)s->proto[j]);
            pr[j] = '\0';
            snprintf(sub[0], sizeof(sub[0]), "%s%s%s%s%s", s->host, s->share[0] && s->share[0] != '/' ? "/" : "", s->share, s->user[0] ? ", " : "", s->user);
            w.pic = "server"; w.label = s->name; w.sub = sub[0]; w.value = pr;
        } else if (i == fs_rn_n) { w.pic = "find"; w.label = "Find servers"; w.sub = "Looks around for a few seconds"; }
        else { w.pic = "plus"; w.label = "Add by address"; w.sub = "SMB (Windows, Mac, NAS) or FTP"; }
        dk_row(k, q, &w, i == at, i == n - 1);
    }
    if (at < fs_rn_n) side(k, "server", fs_rn_list[at].name, "You can play music and films straight from it. The password is kept encrypted, for this handheld only.");
    else if (at == fs_rn_n) side(k, "search", "Find servers", "Looks for computers and disks that share files in your network. Only when you ask.");
    else side(k, "server", "Another one", "When it does not show up: type its address.");
}

/* ---- nearby ---- */

static void nearby(const dk_t *k) {
    SDL_Rect up = {6, 6, 1012, KEYS_Y - 18};
    if (fs_dc_state == DISC_FAIL) {
        static const char *const again[1] = {"Try again"};
        dk_empty(k, up, "wifi", "That didn't work", fs_dc_why);
        keys(k, again, 1, 0, -1);
        return;
    }
    if (fs_dc_nrows == 0 && fs_dc_state == DISC_SEARCH) {
        dk_empty(k, FD_FULL, "search", "Searching\xE2\x80\xA6", "Looking for computers and disks that share files. This takes a few seconds.");
        return;
    }
    if (fs_dc_nrows == 0) {
        static const char *const two[2] = {"Search again", "Add by address"};
        dk_empty(k, up, "search", "No server found", "Some computers don't show themselves. Windows: turn on network discovery. Mac: turn on file sharing. You can still add one by its address.");
        keys(k, two, 2, fs_dc_key, -1);
        return;
    }
    static int first;
    int n = fs_disc_rows(), h = FD_ROW2, vis = ui_rows_fit(614, h, 4), ask = fs_dc_ask >= 0;
    char note[48], sub[160], port[16], pr[16];
    snprintf(note, sizeof(note), fs_dc_state == DISC_SEARCH ? "Searching\xE2\x80\xA6 %d found" : "%d found", fs_dc_nrows);
    ui_scroll_follow(&first, fs_dc_sel, vis, n);
    if (ask) kb_focus_suppress(1);
    dk_head(k, "Nearby", note);
    for (int i = first; i < n && i < first + vis; ++i) {
        SDL_Rect q = {FD_X, 84 + (i - first) * (h + 4), FD_W, h};
        if (i >= fs_dc_nrows) { dk_row(k, q, &(dk_row_t){.label = "Search again", .sub = "Looks around for a few seconds", .pic = "find", .go = 1}, i == fs_dc_sel, i == n - 1); continue; }
        int fi, si = fs_disc_row(i, &fi);
        const nf_found_t *a = &fs_dc_list[si], *b = fi >= 0 ? &fs_dc_list[fi] : NULL;
        int ftp = !strcmp(a->proto, "ftp"), known = fs_disc_saved(a) >= 0 || (b && fs_disc_saved(b) >= 0);
        port[0] = '\0';
        if (!b && a->port && a->port != (ftp ? 21 : 445)) snprintf(port, sizeof(port), ":%d", a->port);
        str_copy(pr, sizeof(pr), b ? "SMB, FTP" : ftp ? "FTP" : "SMB");
        snprintf(sub, sizeof(sub), "%s%s%s%s%s", a->ip, port, a->kind[0] ? ", " : "", a->kind, known ? ", saved" : "");
        dk_row(k, q, &(dk_row_t){.label = b && !strcmp(a->name, a->ip) ? b->name : a->name, .sub = sub, .value = pr, .pic = "server", .go = 1}, i == fs_dc_sel, i == n - 1);
    }
    int fi, si = fs_dc_sel < fs_dc_nrows ? fs_disc_row(fs_dc_sel, &fi) : -1;
    if (si >= 0) side(k, "server", fi >= 0 && !strcmp(fs_dc_list[si].name, fs_dc_list[si].ip) ? fs_dc_list[fi].name : fs_dc_list[si].name, "Found in your network. You can play music and films straight from it.");
    else side(k, "search", "Search again", "Not listed? Go back and add it by its address.");
    if (!ask) return;
    kb_focus_suppress(0);
    static const char *const both[2] = {"SMB", "FTP"};
    char t[96];
    if ((si = fs_disc_row(fs_dc_ask, &fi)) < 0) return;
    snprintf(t, sizeof(t), "Open %s with", fi >= 0 && !strcmp(fs_dc_list[si].name, fs_dc_list[si].ip) ? fs_dc_list[fi].name : fs_dc_list[si].name);
    fs_dots_choice(k, t, "It shares files both ways: pick one.", both, 2, fs_dc_ask_key, 0, 0);
}

void fs_dots_net(const dk_t *k) {
    if (!nf_bin()) dk_empty(k, FD_FULL, "server", "Not in this build", "This build has no pocket-netfs helper, so it can't open network places.");
    else if (!fs_rn_wifi_ok()) dk_empty(k, FD_FULL, "wifi", "Wi-Fi is off", "Turn it on to open the servers in your network. Files only connects when you pick one.");
    else if (fs_disc_on()) nearby(k);
    else if (fs_rn_n == 0) dk_empty(k, FD_FULL, "server", "No server yet", "Open a shared folder of your computer or a disk in your home network, and play from it.");
    else saved(k);
}

/* A folder on a server that is not there (yet). */
void fs_dots_net_empty(const dk_t *k) {
    char t[96];
    int top = !strcmp(fs_cwd, "/");
    if (fs_rnet_loading()) {
        snprintf(t, sizeof(t), "%s takes a moment to answer.", fs_drive_name);
        dk_empty(k, FD_FULL, "server", top ? "Connecting\xE2\x80\xA6" : "Loading\xE2\x80\xA6", t);
    } else if (fs_rnet_error()) {
        char b[260];
        snprintf(b, sizeof(b), "%s: %s", fs_drive_name, fs_rnet_error());
        dk_empty(k, FD_FULL, "server", top ? "Can't connect" : "Can't open it", b);
    } else dk_empty(k, FD_FULL, "folder", "An empty folder", "Nothing here on the server.");
}

/* ---- adding or changing one ---- */

void fs_dots_form(app_ctx_t *ctx, const dk_t *k) {
    fs_form_view_t v;
    if (fs_form_view(&v)) { osk_draw(ctx, k->r); return; }
    const theme_t *th = k->th;
    int st = fs_ntest_state(), px = ui_px(20), h = FD_ROW, vp = ui_px(19);
    const char *name = v.edit ? "Edit server" : "Add server";
    dk_head(k, name, NULL);
    if (st != NT_IDLE) {
        int x = 24 + dots_text_w(name, 5) + 32, w = font_measure(k->f, fs_ntest_text(), px, FONT_SEMIBOLD);
        if (w > 1000 - x) w = 1000 - x;
        font_draw_ellipsis(k->f, k->r, fs_ntest_text(), 1000 - w, kb_ty(40, px), w + 1, px, FONT_SEMIBOLD, st == NT_FAIL ? th->danger_ink : st == NT_OK ? th->text : th->muted);
    }
    for (int i = 0; i < v.n; ++i) {
        const fs_form_row_t *w = &v.row[i];
        SDL_Rect q = {FD_X, 84 + i * (h + 3), 1000, h};
        dk_row(k, q, &(dk_row_t){.label = w->label}, w->foc, i == v.n - 1);
        int vw = font_measure(k->f, w->v, vp, FONT_MEDIUM), foc = kb_row_focused(w->foc), room = 700;
        if (vw > room) vw = room;
        font_draw_ellipsis(k->f, k->r, w->v, q.x + q.w - 18 - vw, kb_ty(q.y + h / 2, vp), vw + 1, vp, FONT_MEDIUM,
                           w->need && !foc ? th->danger_ink : w->quiet || w->need ? kb_row_muted(th, w->foc) : kb_row_fg(th, w->foc));
    }
    const char *const key[3] = {"Save", st == NT_RUN ? "Testing\xE2\x80\xA6" : "Test connection", v.arm ? "Press again to forget" : "Forget server"};
    keys(k, key, v.nkeys, v.key, 2);
}
