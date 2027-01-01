/* SPDX-License-Identifier: AGPL-3.0-only */
/* The tab "Achievements" of Emulation settings (achv_off_tab.h): one row for all systems, one for each,
 * and the options behind Y. */
#include "domains/games/achv_off_tab.h"
#include "domains/games/achv_off.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_library.h"
#include "core/open_request.h"
#include "core/achv_account.h"
#include "core/achv_net.h"
#include "core/kb.h"
#include "core/recents.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define DOT  " \xC2\xB7 "
#define TOP  236
#define GAP  10

static int g_sel, g_top, g_vis = 1;
static int g_sheet, g_y, g_armed;   /* Y */
static const char *const OPT[2] = {"Get again", "Remove from the card"};

static int signed_in(void) { achv_acc_t a = achv_acc(); return a.user[0] && !a.old; }

void achv_tab_open(void) { g_sel = g_top = g_sheet = 0; achv_off_look(); }
int  achv_tab_at(int *n) { achv_off_t s = achv_off(); *n = signed_in() && s.n ? s.n + 1 : 0; return g_sel; }
int  achv_tab_sheet(void) { return g_sheet; }

static int busy(const achv_off_t *s) { return s->st == AO_RUN || s->st == AO_PAUSED || s->st == AO_NO_NET; }
static int con_at(const achv_off_t *s) { return g_sel > 0 && g_sel <= s->n ? s->sys[g_sel - 1].con : -1; }

static void start(app_ctx_t *ctx, int con, int again) {
    if (recents_paused()) shell_toast(ctx, "Incognito is on, so nothing is sent", 0);
    else if (achv_off_start(con, again) != 0) shell_toast(ctx, "One moment\xE2\x80\xA6", 0);
}

static void sheet_action(app_ctx_t *ctx, input_action_t act, const achv_off_t *s) {
    if (act == ACT_BACK && g_armed) { g_armed = 0; return; }
    if (act == ACT_BACK || act == ACT_SEC) { g_sheet = 0; return; }
    if (act == ACT_UP || act == ACT_DOWN) { g_armed = 0; g_y = act == ACT_DOWN; }
    if (act != ACT_CONFIRM) return;
    if (g_y == 1 && !g_armed) { g_armed = 1; return; }
    g_sheet = 0;
    if (g_y == 0) start(ctx, con_at(s), 1);
    else if (achv_off_drop(con_at(s)) != 0) shell_toast(ctx, "One moment\xE2\x80\xA6", 0);
}

static int ready_at(const achv_off_t *s) { return g_sel > 0 && g_sel <= s->n ? s->sys[g_sel - 1].ready : s->ready; }

void achv_tab_on_action(app_ctx_t *ctx, input_action_t act) {
    achv_off_t s = achv_off();
    if (g_sheet) { sheet_action(ctx, act, &s); return; }
    if (!signed_in()) {
        if (act == ACT_CONFIRM) { open_request_set(DOMAIN_SETTINGS, "achv", NULL); shell_push(ctx, DOMAIN_SETTINGS); }
        return;
    }
    if (!s.n || ui_list_nav(act, &g_sel, s.n + 1, g_vis)) return;
    if (busy(&s)) {
        if (act == ACT_CTX) achv_off_stop();
        else if (act == ACT_CONFIRM && g_sel == 0) achv_off_pause(s.st == AO_RUN);
        return;
    }
    if (act == ACT_CONFIRM) start(ctx, con_at(&s), 0);
    else if (act == ACT_SEC && ready_at(&s) > 0) { g_sheet = 1; g_y = g_armed = 0; }
}

const char *achv_tab_hint(void) {
    achv_off_t s = achv_off();
    if (g_sheet) return g_armed ? "[A] Remove  [B] Keep" : "[A] Select  [B] Close";
    if (!signed_in()) return "[A] Sign in  [B] Back";
    if (!s.n) return "[B] Back";
    if (busy(&s)) return g_sel ? "[X] Stop  [B] Back" : s.st == AO_RUN ? "[A] Pause  [X] Stop  [B] Back" : s.st == AO_NO_NET ? "[A] Try again  [X] Stop  [B] Back" : "[A] Go on  [X] Stop  [B] Back";
    return ready_at(&s) > 0 ? "[A] Start  [Y] Options  [B] Back" : "[A] Start  [B] Back";
}

static void games(char *out, size_t cap, int n) { snprintf(out, cap, "%d game%s", n, n == 1 ? "" : "s"); }

static void main_row(const achv_off_t *s, const char **label, char *val, size_t cap) {
    int left = s->all - s->ready;
    val[0] = '\0';
    if (s->st == AO_RUN) *label = "Pause";   /* no system beside it: it would read as pausing only that one */
    else if (s->st == AO_PAUSED) { *label = "Go on"; snprintf(val, cap, "Paused"); }
    else if (s->st == AO_NO_NET) { *label = "Try again"; snprintf(val, cap, "No answer from the site"); }
    else if (!left) { *label = "Look for new ones"; if (s->all) snprintf(val, cap, "All ready"); }
    else { *label = "Start"; games(val, cap, left); if (s->ready) strncat(val, " left", cap - strlen(val) - 1); }   /* also goes on after a stop: only what is missing */
}

static void footer(const achv_off_t *s, char *out, size_t cap) {
    int wait = achv_unsent_count(), none = g_sel > 0 && g_sel <= s->n ? s->sys[g_sel - 1].none : 0;
    out[0] = '\0';
    if (s->st == AO_NO_NET) snprintf(out, cap, "It tries again automatically. Is Wi-Fi on?");
    else if (s->st == AO_PAUSED) snprintf(out, cap, "What is there already stays");
    else if (busy(s) && s->at >= 0 && s->at < s->n) snprintf(out, cap, "Working on %s. You can leave this page, playing a game pauses it", games_lib_console(s->sys[s->at].con)->full_name);
    else if (busy(s)) snprintf(out, cap, "You can leave this page, playing a game pauses it");
    else if (none) snprintf(out, cap, "%d other game%s here %s no achievements", none, none == 1 ? "" : "s", none == 1 ? "has" : "have");
    else if (wait) snprintf(out, cap, "%d achievement%s for Wi-Fi and %s sent automatically", wait, wait == 1 ? " waits" : "s wait", wait == 1 ? "is" : "are");
    else if (!s->ready) snprintf(out, cap, "After this, these games count achievements without Wi-Fi too");
}

static void sys_value(const achv_off_t *s, int i, char *v, size_t cap, double *part) {   /* part < 0: no bar */
    const achv_off_sys_t *o = &s->sys[i];
    int now = busy(s) && s->at == i, done = now && s->todo > 0 ? o->all - s->todo : o->ready;   /* got again: counts from 0 */
    if (done < 0) done = 0;
    *part = now && s->todo > 0 && o->all ? (double)done / o->all : -1;
    if (s->st == AO_LOOK) v[0] = '\0';
    else if (now && s->see > 0) snprintf(v, cap, "Checking %d of %d", s->seen + 1, s->see);
    else if (now && !s->todo) snprintf(v, cap, "Checking");
    else if (!o->all) snprintf(v, cap, "No achievements");
    else snprintf(v, cap, "%d of %d", done, o->all);
}

void achv_tab_dots(const dk_t *k) {
    const theme_t *th = k->th;
    achv_off_t s = achv_off();
    const SDL_Rect all = {6, 70, 1012, 628};
    char v[160], t[96];
    if (!signed_in()) { dk_empty(k, all, "cup", achv_acc().old ? "Sign in again" : "Sign in first", "With your free account at retroachievements.org."); return; }
    if (!s.n) { dk_empty(k, all, "cup", "No games yet", "It works for NES to PSP and Dreamcast. Systems shows the folders."); return; }
    if (g_sel > s.n) g_sel = s.n;
    int h = ui_px(74) < 92 ? ui_px(74) : 92;
    g_vis = (DK_BOT - 74) / (h + 4);
    ui_scroll_follow(&g_top, g_sel, g_vis, s.n + 1);
    for (int i = g_top; i <= s.n && i < g_top + g_vis; ++i) {
        SDL_Rect q = {12, 74 + (i - g_top) * (h + 4), 622, h};
        int foc = i == g_sel, cy = q.y + h / 2;
        gd_ink_t c = gd_ink(k, foc);
        double part = -1;
        dk_row_t w = {.art_w = 82, .value = v};
        if (i == 0) main_row(&s, &w.label, v, sizeof(v));
        else { w.label = games_lib_console(s.sys[i - 1].con)->full_name; sys_value(&s, i - 1, v, sizeof(v), &part); }
        if (part >= 0) w.sub = " ";
        int x = dk_row(k, q, &w, foc, i == s.n);
        if (part >= 0) {
            int lit = (int)(part * 20);
            dots_field(k->r, x, cy + 12, 20, 1, lit, 12, 0.7f, c.ink, c.off);
            if (lit < 20) gd_dots(k, x + lit * 12, cy + 12, 1, 1, 0, 1, 12, 0.8f, s.st == AO_RUN ? DOTS_LIVE : c.mut);
        }
        if (!i) { dots_pic(k->r, s.st == AO_RUN ? "pause" : busy(&s) ? "play" : "save", q.x + 50, cy, 2.6f, c.ink, DOTS_CENTER); continue; }
        const char *tag = games_lib_console(s.sys[i - 1].con)->tag;
        float p = 3;
        while (p > 1.8f && dots_caps_w(tag, p) > 76) p -= 0.1f;
        dots_caps(k->r, tag, q.x + 50, cy - (int)(3.5f * p), p, c.ink, DOTS_CENTER);
    }
    const int x = 668, w = 328;
    dk_tile(k, (SDL_Rect){646, 76, 372, 622});
    if (s.st == AO_LOOK) {
        dk_art(k, "cup", 832, 240, 6.4f);
        dk_text(k, "Looking at the card\xE2\x80\xA6", x, 440, w, 22, 2, FONT_SEMIBOLD, th->muted);
        return;
    }
    dk_art(k, "cup", 832, 176, 5.4f);
    snprintf(t, sizeof(t), "%d", s.ready);
    dots_text(k->r, t, 666, 276, 8, th->text, DOTS_LEFT);
    if (busy(&s)) snprintf(t, sizeof(t), "ready without Wi-Fi so far");   /* how many there are is known at the end */
    else snprintf(t, sizeof(t), "of %d game%s ready without Wi-Fi", s.all, s.all == 1 ? "" : "s");
    int y = 372 + dk_text(k, t, x, 372, w, 20, 2, FONT_SEMIBOLD, th->muted) + 16;
    if (!busy(&s)) {
        int lit = s.all > 0 ? (s.ready * 100 + s.all / 2) / s.all : 0;
        if (s.ready && !lit) lit = 1;
        gd_dots(k, 664, y, 20, 5, 0, 100, 16.6f, 0.72f, th->track);
        gd_dots(k, 664, y, 20, 5, 0, lit, 16.6f, 0.76f, th->text);
        y += 84 + 18;
    } else if (s.st == AO_RUN && s.left_s >= 0) {
        if (s.left_s < 60) snprintf(t, sizeof(t), "Less than a minute left");
        else snprintf(t, sizeof(t), "About %d min left", (s.left_s + 30) / 60);
        y += dk_text(k, t, x, y, w, 24, 2, FONT_SEMIBOLD, th->text) + 12;
    }
    footer(&s, v, sizeof(v));
    dk_text(k, v, x, y, w, 19, (690 - y) / (ui_px(19) + 7), FONT_MEDIUM, th->muted);
}

static void middle(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const char *head, const char *text) {
    int px = ui_px(32), bp = ui_px(24);
    font_draw_center(f, r, head, SCREEN_W / 2, kb_ty(350, px), px, FONT_SEMIBOLD, th->text);
    font_draw_center(f, r, text, SCREEN_W / 2, kb_ty(350 + px / 2 + bp / 2 + 18, bp), bp, FONT_MEDIUM, th->muted);
}

void achv_tab_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    achv_off_t s = achv_off();
    if (!signed_in()) { middle(r, f, th, achv_acc().old ? "Sign in again" : "Sign in first", "With your free account at retroachievements.org"); return; }
    if (!s.n) { middle(r, f, th, "No games for this yet", "It works for NES to PSP and Dreamcast, see Systems for the folders"); return; }
    if (g_sel > s.n) g_sel = s.n;
    const int x = 32, w = 960, big = ui_px(52), tp = ui_px(24), lp = ui_px(25), vp = ui_px(21), foot = ui_m()->meta_px + 16, rh = ui_px(84), cy0 = 192;
    char t[96], v[160];
    snprintf(t, sizeof(t), "%d", s.ready);
    if (s.st == AO_LOOK) font_draw(f, r, "Looking at the card\xE2\x80\xA6", x + 6, kb_ty(cy0, tp), tp, FONT_MEDIUM, th->muted);
    else {
        font_draw_tnum(f, r, t, x + 6, kb_ty(cy0, big), big, FONT_BOLD, th->text);
        int nx = x + 6 + font_measure_tnum(f, t, big, FONT_BOLD) + 14;
        if (busy(&s)) snprintf(t, sizeof(t), "game%s ready for offline so far", s.ready == 1 ? "" : "s");   /* how many there are is known at the end */
        else snprintf(t, sizeof(t), "of %d game%s ready for offline", s.all, s.all == 1 ? "" : "s");
        font_draw(f, r, t, nx, kb_ty(cy0 + (big - tp) / 3, tp), tp, FONT_MEDIUM, th->muted);
        if (s.st == AO_RUN && s.left_s >= 0) {
            if (s.left_s < 60) snprintf(t, sizeof(t), "Less than a minute left");
            else snprintf(t, sizeof(t), "About %d min left", (s.left_s + 30) / 60);
            font_draw_right(f, r, t, x + w - 6, kb_ty(cy0 + (big - tp) / 3, vp), vp, FONT_MEDIUM, th->muted);
        }
    }
    g_vis = ui_rows_fit(ui_content_bot() - foot - 8 - TOP, rh, GAP);
    ui_scroll_follow(&g_top, g_sel, g_vis, s.n + 1);
    for (int i = g_top, y = TOP; i <= s.n && i < g_top + g_vis; ++i, y += rh + GAP) {
        int foc = i == g_sel && !kb_focus_suppressed(), cy = y + rh / 2, tx = x + 28;
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        const char *label;
        kb_row(r, th, x, y, w, rh, foc);
        if (i == 0) main_row(&s, &label, v, sizeof(v));
        else {
            const achv_off_sys_t *o = &s.sys[i - 1];
            label = games_lib_console(o->con)->full_name;
            games_icon_draw_box(r, games_icon_for_con(o->con), 72, 32, x + 16, cy - 16, fg);
            tx = x + 104;
            int now = busy(&s) && s.at == i - 1, done = now && s.todo > 0 ? o->all - s.todo : o->ready;   /* got again: counts from 0 */
            if (done < 0) done = 0;
            if (s.st == AO_LOOK) v[0] = '\0';
            else if (now && s.see > 0) snprintf(v, sizeof(v), "Checking %d of %d", s.seen + 1, s.see);
            else if (now && !s.todo) snprintf(v, sizeof(v), "Checking");
            else if (!o->all) snprintf(v, sizeof(v), "No achievements");
            else snprintf(v, sizeof(v), "%d of %d", done, o->all);
            /* Only while games are got: on a finished system it would stand full, then start again on the next. */
            if (now && s.todo > 0 && o->all) kb_bar(r, tx, y + rh - 14, w - 104 - 28, 6, (double)done / o->all, foc ? th->control : th->surface_2, th->accent);
        }
        int vw = font_measure_tnum(f, v, vp, FONT_MEDIUM);
        font_draw_tnum_right(f, r, v, x + w - 28, kb_ty(cy, vp), vp, FONT_MEDIUM, mu);
        font_draw_ellipsis(f, r, label, tx, kb_ty(cy, lp), x + w - 28 - vw - 20 - tx, lp, FONT_SEMIBOLD, fg);
    }
    footer(&s, v, sizeof(v));
    font_draw_ellipsis(f, r, v, x + 6, ui_content_bot() - foot, w - 12, ui_m()->meta_px, FONT_REGULAR, th->muted);
}

void achv_tab_sheet_render(app_ctx_t *ctx, SDL_Renderer *r) {
    static kb_slide_t slide;
    achv_off_t s = achv_off();
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    if (ui_dots()) {
        dk_row_t v[2] = {{.label = OPT[0]}, {.label = g_armed ? ui_ab("Press A again to remove") : OPT[1], .sub = "What you have unlocked always stays", .danger = 1}};
        dk_menu(&(dk_t){r, f, th}, con_at(&s) < 0 ? "All systems" : games_lib_console(con_at(&s))->full_name, v, 2, g_y);
        return;
    }
    const int w = 680, pad = 20, ch = ui_px(84), hp = ui_px(28), sp = ui_px(20), lp = ui_px(24), np = ui_px(18);
    int head = 24 + hp + 10 + sp + 18, foot = np + 32, h = head + 2 * ch + 8 + foot, top = ui_content_top();
    int x = (SCREEN_W - w) / 2, y = top + (ui_content_bot() - top - h) / 2, tw = w - 2 * pad, con = con_at(&s);
    char sub[48];
    games(sub, sizeof(sub), ready_at(&s));
    strncat(sub, " ready for offline", sizeof(sub) - strlen(sub) - 1);
    kb_veil(r, th, 0, 0, SCREEN_W, ui_content_bot());
    draw_rrect_bordered(r, x, y, w, h, 32, KB_PANEL_EDGE, th->bg, th->control);
    font_draw_ellipsis(f, r, con < 0 ? "All systems" : games_lib_console(con)->full_name, x + pad + 8, kb_ty(y + 24 + hp / 2, hp), tw - 16, hp, FONT_BOLD, th->text);
    font_draw(f, r, sub, x + pad + 8, kb_ty(y + 34 + hp + sp / 2, sp), sp, FONT_MEDIUM, th->muted);
    int ry = y + head;
    for (int i = 0; i < 2; ++i) draw_rrect(r, x + pad, ry + i * (ch + 8), tw, ch, 20, th->surface);
    if (!g_armed) kb_focus_slide(r, th, &slide, x + pad, ry + g_y * (ch + 8), tw, ch);
    for (int i = 0; i < 2; ++i) {
        int foc = i == g_y, yy = ry + i * (ch + 8);
        SDL_Color fg = kb_row_fg(th, foc);
        if (foc && g_armed) fg = kb_armed_row(r, th, x + pad, yy, tw, ch, 1);
        font_draw_ellipsis(f, r, foc && g_armed ? ui_ab("Press A again to remove") : OPT[i], x + pad + 22, kb_ty(yy + ch / 2, lp), tw - 44, lp, FONT_SEMIBOLD, fg);
    }
    font_draw_ellipsis(f, r, "What you have unlocked always stays", x + pad + 8, kb_ty(y + h - foot / 2, np), tw - 16, np, FONT_MEDIUM, th->muted);
}
