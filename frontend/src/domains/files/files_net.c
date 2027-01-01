/* SPDX-License-Identifier: AGPL-3.0-only */
/* Files -> Network: the LAN web companion card (docs/web-companion.md).
 * State comes from core/webd_client (cached, polled off-thread). Keybed look:
 * flat keys, tabular URL/PIN digits, the QR as one filled rect per dark module
 * (cached in a texture, rebuilt when the daemon rotates the token). */
#include "domains/files/files_dots.h"
#include "core/dev_mode.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/types.h"
#include "core/ui.h"
#include "core/webd_client.h"
#include "core/kb_form.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define MX 32
#define ROW_W (SCREEN_W - 2 * MX)
#define QMOD 6
#define QQUIET 4
#define VIS_SESS 3

enum { N_TOGGLE = 0, N_KEY_A = 1, N_KEY_B = 2, N_SESS = 3 };
static int g_sel = N_TOGGLE;
static SDL_Texture *g_qr_tex;
static unsigned g_qr_gen = ~0u;
static int g_qr_px;

int fs_net_sel(void) { return g_sel; }
void fs_net_enter(void) { g_sel = N_TOGGLE; }

static int is_on(const webd_status_t *s) { return s->reachable && !strcmp(s->state, "on"); }
static int is_problem(const webd_status_t *s) {
    return s->reachable && s->enabled && strcmp(s->state, "on") != 0 && strcmp(s->state, "off") != 0;
}

/* Focusable items for the current state, in up/down order. */
static int nav_items(const webd_status_t *s, int *ids) {
    int n = 0;
    if (!s->reachable) return 0;
    ids[n++] = N_TOGGLE;
    if (is_on(s)) {
        ids[n++] = N_KEY_A;
        if (s->nsessions > 0) ids[n++] = N_KEY_B;
        for (int i = 0; i < s->nsessions; ++i) ids[n++] = N_SESS + i;
    } else if (is_problem(s)) ids[n++] = N_KEY_A;
    return n;
}

static void move_sel(const webd_status_t *s, int dir) {
    int ids[16], n = nav_items(s, ids), cur = 0;
    if (n == 0) return;
    for (int i = 0; i < n; ++i) if (ids[i] == g_sel) cur = i;
    g_sel = ids[(cur + dir + n) % n];
}

static void send(app_ctx_t *ctx, const char *cmd, const char *ok) {
    if (webd_command(cmd) != 0) shell_toast(ctx, dev_snapshot_active() ? "Snapshot mode: companion untouched" : "Companion busy, try again", 1);
    else if (ok) shell_toast(ctx, ok, 0);
}

int fs_net_action(app_ctx_t *ctx, input_action_t act) {
    webd_status_t s; webd_get(&s);
    int ids[16], n = nav_items(&s, ids), ok = 0;
    for (int i = 0; i < n; ++i) if (ids[i] == g_sel) ok = 1;
    if (!ok) g_sel = N_TOGGLE;
    if (act == ACT_UP) { move_sel(&s, -1); return 1; }
    if (act == ACT_DOWN) { move_sel(&s, 1); return 1; }
    if ((act == ACT_LEFT || act == ACT_RIGHT) && is_on(&s) && s.nsessions > 0 &&
        (g_sel == N_KEY_A || g_sel == N_KEY_B)) {
        g_sel = (g_sel == N_KEY_A) ? N_KEY_B : N_KEY_A;
        return 1;
    }
    if (act != ACT_CONFIRM) return 0;
    if (!s.reachable) { shell_toast(ctx, "Companion service is not running", 1); return 1; }
    if (g_sel == N_TOGGLE) send(ctx, s.enabled ? "DISABLE" : "ENABLE", NULL);
    else if (g_sel == N_KEY_A) is_on(&s) ? send(ctx, "NEWPIN", "New pin ready") : send(ctx, "RETRY", "Checking again");
    else if (g_sel == N_KEY_B) send(ctx, "REVOKE_ALL", "All browsers signed out");
    else if (g_sel >= N_SESS && g_sel - N_SESS < s.nsessions) {
        char cmd[40] = "REVOKE ";
        size_t l = strlen(cmd);
        for (const char *p = s.sessions[g_sel - N_SESS].id; *p && l + 1 < sizeof cmd; ++p)
            if (isalnum((unsigned char)*p)) cmd[l++] = *p;
        cmd[l] = '\0';
        send(ctx, cmd, "Browser signed out");
        if (g_sel > N_SESS) --g_sel;
    }
    return 1;
}

const char *fs_net_hint(void) {
    webd_status_t s; webd_get(&s);
    const char *base = "[L1/R1] Tab   ";
    static char h[96];
    const char *mid = "[A] Toggle   [B] Back";
    if (!s.reachable) mid = "[B] Back";
    else if (g_sel == N_KEY_A) mid = is_on(&s) ? "[A] New Pin   [B] Back" : "[A] Retry   [B] Back";
    else if (g_sel == N_KEY_B) mid = "[A] Sign Out All   [B] Back";
    else if (g_sel >= N_SESS) mid = "[A] Revoke   [B] Back";
    else if (s.enabled) mid = "[A] Turn Off   [B] Back";
    else mid = "[A] Turn On   [B] Back";
    snprintf(h, sizeof h, "%s%s", base, mid);
    return h;
}

static void build_qr(SDL_Renderer *r, const webd_status_t *s) {
    if (g_qr_tex) { SDL_DestroyTexture(g_qr_tex); g_qr_tex = NULL; }
    g_qr_gen = s->qr_gen;
    if (s->qr_size <= 0) return;
    int px = (s->qr_size + 2 * QQUIET) * QMOD;
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, px, px);
    if (!t) return;
    SDL_Texture *prev = SDL_GetRenderTarget(r);
    SDL_SetRenderTarget(r, t);
    SDL_SetRenderDrawColor(r, 0xFF, 0xFF, 0xFF, 0xFF);   /* dark on light in every theme */
    SDL_RenderClear(r);
    SDL_SetRenderDrawColor(r, 0x1C, 0x20, 0x1F, 0xFF);
    for (int row = 0; row < s->qr_size; ++row)
        for (int col = 0; col < s->qr_size; ++col)
            if (s->qr[row][col] == '1') {
                SDL_Rect m = {(QQUIET + col) * QMOD, (QQUIET + row) * QMOD, QMOD, QMOD};
                SDL_RenderFillRect(r, &m);
            }
    SDL_SetRenderTarget(r, prev);
    g_qr_tex = t; g_qr_px = px;
}

static void header(app_ctx_t *ctx, SDL_Renderer *r, const webd_status_t *s, int y) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    const char *sub = !s->reachable ? "Service not running"
        : is_on(s) ? "On \xC2\xB7 local network only, pin protected"
        : !s->enabled ? "Off \xC2\xB7 manage files from a browser on your Wi-Fi"
        : !strcmp(s->state, "no_network") ? "Waiting for Wi-Fi"
        : !strcmp(s->state, "port_busy") ? "Port in use" : "Needs attention";
    if (m->console) {   /* a 100 px row: globe tile, name, state in words, toggle */
        int foc = g_sel == N_TOGGLE && s->reachable, rh = m->row_h, cy = y + rh / 2, tg = kb_toggle_w();
        kb_row(r, th, MX, y, ROW_W, rh, foc);
        SDL_Color fg = s->reachable ? kb_row_fg(th, foc) : kb_row_muted(th, foc);
        fs_tile(r, th, MX + m->row_pad, cy, ICON_GLOBE, foc, fg);
        int tx = MX + m->row_pad + m->icon_tile + 20, tw = MX + ROW_W - m->row_pad - tg - 20 - tx;
        font_draw_ellipsis(f, r, "Web companion", tx, kb_ty(cy - rh * 15 / 100, m->primary_px), tw, m->primary_px, FONT_SEMIBOLD, fg);
        font_draw_ellipsis(f, r, sub, tx, kb_ty(cy + rh * 17 / 100, m->secondary_px), tw, m->secondary_px, FONT_MEDIUM, kb_row_muted(th, foc));
        if (s->reachable) kb_toggle(r, th, MX + ROW_W - m->row_pad - tg, cy - kb_toggle_h() / 2, s->enabled);
        return;
    }
    SDL_Color fg = kb_key(r, th, MX, y, ROW_W, 72, KEY_ALPHA, g_sel == N_TOGGLE && s->reachable);
    sprite_icon(r, ICON_GLOBE, 32, MX + 40, y + 36, s->reachable ? fg : kb_row_muted(th, g_sel == N_TOGGLE && s->reachable));
    font_draw(f, r, "Web companion", MX + 76, kb_ty(y + 25, 22), 22, FONT_SEMIBOLD, s->reachable ? fg : kb_row_muted(th, g_sel == N_TOGGLE && s->reachable));
    font_draw_ellipsis(f, r, sub, MX + 76, kb_ty(y + 51, 16), ROW_W - 76 - 100, 16, FONT_MEDIUM, kb_row_muted(th, g_sel == N_TOGGLE && s->reachable));
    if (s->reachable) kb_toggle(r, th, MX + ROW_W - 24 - KB_TOGGLE_W, y + 21, s->enabled);
}

static void draw_pin(font_ctx_t *f, SDL_Renderer *r, const theme_t *th, const char *pin, int x, int y, int px) {
    char a[4] = "", b[4] = "";
    size_t n = strlen(pin);
    if (n == 6) { memcpy(a, pin, 3); memcpy(b, pin + 3, 3); a[3] = b[3] = '\0'; }
    else snprintf(a, sizeof a, "%.3s", pin);
    int w = font_draw_tnum(f, r, a, x, y, px, FONT_SEMIBOLD, th->text);
    if (b[0]) font_draw_tnum(f, r, b, x + w + px * 11 / 32, y, px, FONT_SEMIBOLD, th->text);
}

static void lists(app_ctx_t *ctx, SDL_Renderer *r, const webd_status_t *s, int y) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int c = m->console, cw = (ROW_W - 24) / 2, rx = MX + cw + 24;
    int rp = c ? 72 : 52, rh = c ? 64 : 48, top = c ? 34 : 30, vis = c ? ui_rows_fit(KB_CONTENT_H - 8 - y - top, rh, rp - rh) : VIS_SESS;
    int pp = c ? m->primary_px - 4 : 18, mp = ui_meta_px(), ep = ui_value_px();
    char cnt[32];
    snprintf(cnt, sizeof cnt, "%d connected", s->nsessions);
    kb_section_label(r, f, th, MX, y, cw, "Browsers", cnt);
    kb_section_label(r, f, th, rx, y, cw, "Uploads", s->uploads_active > 0 ? "In progress" : NULL);
    static int g_sess_first;   /* edge scrolling */
    ui_scroll_follow(&g_sess_first, g_sel >= N_SESS ? g_sel - N_SESS : 0, vis, s->nsessions);
    int start = g_sess_first;
    if (s->nsessions == 0)
        font_draw(f, r, "No browsers connected yet", MX + 14, kb_ty(y + (c ? 64 : 54), ep), ep, FONT_MEDIUM, th->muted);
    for (int i = start, row = 0; i < s->nsessions && row < vis; ++i, ++row) {
        int ry = y + top + row * rp, foc = (g_sel == N_SESS + i);
        kb_list_row(r, th, MX, ry, cw, rh, foc);
        const webd_session_t *w = &s->sessions[i];
        int tw = cw - (c ? 140 : 150);
        font_draw_ellipsis(f, r, w->label[0] ? w->label : "Browser", MX + 16, kb_ty(ry + (c ? rh * 35 / 100 : 17), pp), tw, pp, FONT_SEMIBOLD, kb_row_fg(th, foc));
        font_draw_ellipsis(f, r, w->ip, MX + 16, kb_ty(ry + (c ? rh * 72 / 100 : 37), mp), tw, mp, FONT_REGULAR, kb_row_muted(th, foc));
        if (foc) font_draw_right(f, r, "Revoke", MX + cw - 16, kb_ty(ry + rh / 2, mp), mp, FONT_MEDIUM,
                                 kb_row_focused(foc) ? th->inv_fg : th->danger_ink);
    }
    if (s->nuploads == 0)
        font_draw(f, r, "No transfers", rx + 14, kb_ty(y + (c ? 64 : 54), ep), ep, FONT_MEDIUM, th->muted);
    for (int i = 0; i < s->nuploads && i < (c ? vis : 3); ++i) {
        int ry = y + top + i * rp;
        const webd_upload_t *u = &s->uploads[i];
        double frac = u->total > 0 ? (double)u->bytes / (double)u->total : 0.0;
        if (frac > 1.0) frac = 1.0;
        char pct[12]; snprintf(pct, sizeof pct, "%d%%", (int)(frac * 100.0));
        font_draw_ellipsis(f, r, u->name, rx + 16, kb_ty(ry + (c ? 18 : 15), pp), cw - 100, pp, FONT_SEMIBOLD, th->text);
        font_draw_tnum_right(f, r, pct, rx + cw - 16, kb_ty(ry + (c ? 18 : 15), mp), mp, FONT_MEDIUM, th->muted);
        kb_progress(r, th, rx + 16, ry + (c ? 42 : 32), cw - 32, frac);
    }
}

static void card_on(app_ctx_t *ctx, SDL_Renderer *r, const webd_status_t *s, int qy) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int c = m->console;
    if (g_qr_gen != s->qr_gen || (!g_qr_tex && s->qr_size > 0)) build_qr(r, s);
    int qw = g_qr_tex ? g_qr_px : (33 + 2 * QQUIET) * QMOD;
    if (g_qr_tex) { SDL_Rect d = {MX, qy, g_qr_px, g_qr_px}; SDL_RenderCopy(r, g_qr_tex, NULL, &d); }
    else draw_rrect(r, MX, qy, qw, qw, KB_R_PANEL, th->track);
    int x = MX + qw + 28, kh = c ? m->key_h : 56, kp = c ? m->primary_px - 4 : 20;
    font_draw_ellipsis(f, r, "On a phone or computer on the same Wi-Fi, open:", x, kb_ty(qy + (c ? 14 : 12), c ? m->meta_px : 18), MX + ROW_W - x,
                       c ? m->meta_px : 18, FONT_MEDIUM, th->muted);
    font_draw_tnum(f, r, s->url, x, kb_ty(qy + (c ? 54 : 48), c ? 32 : 28), c ? 32 : 28, FONT_SEMIBOLD, th->text);
    font_draw(f, r, "Pin", x, kb_ty(qy + (c ? 92 : 94), ui_meta_px()), ui_meta_px(), FONT_MEDIUM, th->muted);
    draw_pin(f, r, th, s->pin, x, kb_ty(qy + (c ? 136 : 144), c ? 56 : 64), c ? 56 : 64);
    int ky = qy + qw - kh, k1 = c ? 220 : 190, k2 = c ? 250 : 220;
    SDL_Color lg = kb_key(r, th, x + 5, ky, k1, kh, KEY_ALPHA, g_sel == N_KEY_A);
    font_draw_center(f, r, "New pin", x + 5 + k1 / 2, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, lg);
    if (s->nsessions > 0) {
        char lbl[32]; snprintf(lbl, sizeof lbl, "Sign out all");
        int bx = x + 5 + k1 + 25;
        lg = kb_key(r, th, bx, ky, k2, kh, KEY_MOD, g_sel == N_KEY_B);
        font_draw_center(f, r, lbl, bx + k2 / 2, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, lg);
    }
    lists(ctx, r, s, qy + qw + (c ? 16 : 20));
}

void fs_net_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    webd_status_t s; webd_interest(); webd_get(&s);
    int ids[16], n = nav_items(&s, ids), ok = 0;
    for (int i = 0; i < n; ++i) if (ids[i] == g_sel) ok = 1;
    if (!ok) g_sel = N_TOGGLE;
    const ui_metrics_t *m = ui_m();
    int hy = m->console ? KB_TABS_Y + m->tabs_h + 12 : 142;
    header(ctx, r, &s, hy);
    if (is_on(&s)) { card_on(ctx, r, &s, m->console ? hy + m->row_h + 16 : 230); return; }
    const char *title, *body;
    if (!s.reachable) { title = "Companion not running"; body = "The web companion service isn't running.\nRestart the handheld to bring it back."; }
    else if (!s.enabled) { title = "Companion is off"; body = "Turn it on to manage files from a browser\non your Wi-Fi. Local network only, PIN protected."; }
    else if (!strcmp(s.state, "no_network")) { title = "Connect to Wi-Fi first"; body = "Settings \xE2\x86\x92 Network \xE2\x86\x92 Wi-Fi"; }
    else if (!strcmp(s.state, "port_busy")) { title = "Port in use"; body = "Another program is using the companion port.\nClose it, then retry."; }
    else { title = "Companion error"; body = s.error[0] ? s.error : "Something went wrong. Try again."; }
    empty_state_t es = {PH_WIFI, title, body, NULL, NULL};
    int has_key = is_problem(&s);
    int ey = m->console ? hy + m->row_h + 16 : 230, kh = m->console ? m->key_h : 56, kp = m->console ? m->primary_px - 4 : 20;
    int ky = m->console ? KB_CONTENT_H - 16 - kh : 592;
    empty_state_render(r, f, th, MX, ey, ROW_W, (has_key ? ky - 32 - ey : KB_CONTENT_H - 8 - ey), &es);
    if (has_key) {
        int kw = m->console ? 240 : 200;
        SDL_Color lg = kb_key(r, th, SCREEN_W / 2 - kw / 2, ky, kw, kh, KEY_PRI, g_sel == N_KEY_A);
        font_draw_center(f, r, "Retry", SCREEN_W / 2, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, lg);
    }
}
