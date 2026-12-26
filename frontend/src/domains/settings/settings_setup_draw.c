/* SPDX-License-Identifier: AGPL-3.0-only */
/* First-boot setup wizard: drawing (state and input in settings_setup.c). Each
 * step fills the content area (it hides the settings pane), with a step
 * counter, a title, a short line and the step's choices; keys sit at the
 * bottom left like every Keybed panel. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_setup.h"
#include "domains/settings/settings_sys.h"
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/settings_net.h"
#include "core/clock.h"
#include "core/kb.h"
#include "core/logo.h"
#include "core/prefs.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define X0 64
#define W0 (SCREEN_W - 2 * X0)
#define KEY_Y (KB_CONTENT_H - (ui_console() ? 24 : 30) - pn_key_h())
#define BODY_Y g_body_y   /* modern 262; console: just under the step's title and line */
#define CON (ui_console())

static int g_body_y = 262;
/* Card height between the body top and the keys. */
static int card_h(int modern) { return CON ? KEY_Y - 24 - BODY_Y : modern; }

static void head(app_ctx_t *ctx, SDL_Renderer *r, int step, const char *title, const char *sub) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    char n[24];
    int sp = pn_sub_px(), tp = CON ? ui_m()->title_px : 30, bp = pn_body_px(), dy = CON ? 106 : 100;
    snprintf(n, sizeof(n), "Step %d of %d", step + 1, ST_COUNT);   /* the one progress cue */
    font_draw(f, r, n, X0, kb_ty(dy + 4, sp), sp, FONT_MEDIUM, th->muted);
    int ty = CON ? 116 + tp * 7 / 10 : 162, y = CON ? ty + tp / 2 + 10 : 190;
    if (title) font_draw(f, r, title, X0, kb_ty(ty, tp), tp, FONT_SEMIBOLD, th->text);
    if (sub) y = font_draw_wrapped(f, r, sub, X0, y, W0, bp, CON ? pn_line(bp) : 26, FONT_MEDIUM, th->muted);
    g_body_y = CON ? y + 20 : 262;
}

static void keys(app_ctx_t *ctx, SDL_Renderer *r, const char *a, int sa, const char *b, int sb, int sel) {
    const char *lbl[2] = {a, b};
    int st[2] = {sa, sb};
    sys_keys(ctx, r, X0, KEY_Y, lbl, st, b ? 2 : 1, sel);
}

static void welcome(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    head(ctx, r, ST_WELCOME, NULL, NULL);
    int lh = 168, lw = logo_width(LOGO_LOCKUP, lh);   /* the brand lockup, theme variant */
    if (lw > 0) logo_draw(r, LOGO_LOCKUP, logo_is_dark(th), (SCREEN_W - lw) / 2, 228, lh, 255);
    else pocket_wordmark_draw(f, r, th, (SCREEN_W - 260) / 2, 300, 60, 255);
    int wp = CON ? ui_m()->title_px : 26, bp = CON ? pn_value_px() : 18, mp = pn_sub_px();
    font_draw_center(f, r, "Welcome", SCREEN_W / 2, kb_ty(CON ? 456 : 452, wp), wp, FONT_SEMIBOLD, th->text);
    font_draw_center(f, r, "A few quick steps and you're ready to play.",
                     SCREEN_W / 2, kb_ty(CON ? 506 : 492, bp), bp, FONT_MEDIUM, th->muted);
    font_draw_center(f, r, "Language: English (more languages later)", SCREEN_W / 2, kb_ty(CON ? 544 : 526, mp), mp, FONT_MEDIUM, th->muted);
    keys(ctx, r, "Let's go", KEY_PRI, NULL, 0, 0);
}

/* A miniature of theme t inside (x, y, w, h). */
/* A choice card: its picture on top, its name under it. Focused = the plate. */
static void card(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int foc) {
    if (kb_row_focused(foc)) kb_focus_cell(r, th, x, y, w, h);
    else draw_rrect(r, x, y, w, h, KB_R_CELL, th->surface);
}

static void theme_card(SDL_Renderer *r, const theme_t *t, int x, int y, int w, int h) {
    draw_rrect(r, x, y, w, h, KB_R_ROW, t->bg);
    draw_rrect(r, x, y, w, 30, KB_R_ROW, t->band);
    draw_rect(r, x, y + 16, w, 14, t->band);
    draw_rrect(r, x + 16, y + 46, w - 32, 40, 10, t->surface);
    draw_rrect(r, x + 28, y + 60, (w - 32) / 2, 12, 6, t->text);
    draw_rrect(r, x + 16, y + 98, w - 32, 40, 10, t->focus_fill);
    draw_rrect(r, x + 28, y + 112, (w - 32) / 3, 12, 6, t->muted);
    draw_rrect(r, x + 16, y + h - 46, 64, 30, 10, t->accent);
    draw_rrect(r, x + 88, y + h - 46, 64, 30, 10, t->esc);
    draw_rrect(r, x + 160, y + h - 46, 30, 30, 10, t->play);
}

static void theme_step(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    head(ctx, r, ST_THEME, "Choose a theme", "Move left and right to try each one. You can change it later in settings \xC2\xB7 look.");
    int cw = (W0 - 2 * 40) / THEME_COUNT, h = card_h(300), np = CON ? ui_m()->primary_px : 22, mp = pn_sub_px();
    for (int i = 0; i < THEME_COUNT; ++i) {
        int x = X0 + i * (cw + 40), y = BODY_Y;
        int foc = i == s->sel;
        card(r, th, x, y, cw, h, foc);
        theme_card(r, &THEMES[i], x + 16, y + 16, cw - 32, h - 100);
        char name[24];
        kb_copy(name, sizeof(name), THEMES[i].name);
        font_draw(f, r, name, x + 20, kb_ty(y + h - (CON ? 56 : 52), np), np, FONT_SEMIBOLD, kb_row_fg(th, foc));
        font_draw(f, r, i == 0 ? "Light" : "Dark", x + 20, kb_ty(y + h - (CON ? 24 : 22), mp), mp, FONT_MEDIUM, kb_row_muted(th, foc));
    }
    keys(ctx, r, "Next", KEY_PRI, NULL, 0, -1);
}

/* Interface cards: a miniature of each look (big rows vs. dense rows). */
static void ui_card(SDL_Renderer *r, const theme_t *t, int x, int y, int w, int h, int console) {
    draw_rrect(r, x, y, w, h, KB_R_ROW, t->bg);
    int band = console ? 34 : 26;
    draw_rrect(r, x, y, w, band, KB_R_ROW, t->band);
    draw_rect(r, x, y + band - 12, w, 12, t->band);
    draw_rrect(r, x + 14, y + band / 2 - 6, console ? 110 : 80, 12, 6, t->text);
    int gap = console ? 8 : 6, n = console ? 3 : 5, ry = y + band + 12;
    int rh = (h - band - 24 - (n - 1) * gap) / n;   /* the rows fill the miniature */
    for (int i = 0; i < n; ++i, ry += rh + gap) {
        int foc = (i == 0);
        draw_rrect(r, x + 14, ry, w - 28, rh, console ? 14 : 8, foc ? t->inv_fill : t->surface);
        int tile = console ? rh - 12 : 0;
        if (tile) draw_rrect(r, x + 26, ry + (rh - tile) / 2, tile, tile, 9, foc ? t->inv_fg : t->surface_2);
        SDL_Color ink = foc ? t->inv_fg : t->text;
        draw_rrect(r, x + 26 + (tile ? tile + 12 : 0), ry + rh / 2 - (console ? 7 : 5), (w - 28) / (console ? 2 : 3), console ? 14 : 10, 5, ink);
    }
}

/* Name line inside a card of height h with `below` px of text under it. */
static int y_name(int h, int below) { return h - below; }

static void ui_step(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    head(ctx, r, ST_UI, "Choose your interface", "Both have every menu. You can switch later in settings \xC2\xB7 look.");
    int cw = (W0 - 32) / 2;
    static const char *const name[2] = {"Console ui", "Modern ui"};
    static const char *const what[2] = {"Big text and big buttons. Easy from arm's length. Recommended.",
                                        "Smaller text, more on each screen."};
    int h = card_h(312), np = CON ? ui_m()->primary_px : 24, dp = CON ? pn_sub_px() : 18, bp = CON ? pn_sub_px() : 18;
    int ny = y_name(h, CON ? 2 * pn_line(bp) + 34 : 76);
    for (int i = 0; i < 2; ++i) {
        int x = X0 + i * (cw + 32), y = BODY_Y;
        int foc = i == s->sel;
        card(r, th, x, y, cw, h, foc);
        ui_card(r, th, x + 16, y + 16, cw - 32, ny - 46, i == 0);
        font_draw(f, r, name[i], x + 24, kb_ty(y + ny, np), np, FONT_SEMIBOLD, kb_row_fg(th, foc));
        if (i == 0) font_draw_right(f, r, "Default", x + cw - 24, kb_ty(y + ny, dp), dp, FONT_MEDIUM, foc ? kb_row_muted(th, 1) : th->accent_ink);
        font_draw_wrapped(f, r, what[i], x + 24, y + ny + (CON ? 22 : 20), cw - 48, bp, CON ? pn_line(bp) : 24, FONT_MEDIUM, kb_row_muted(th, foc));
    }
    keys(ctx, r, "Next", KEY_PRI, NULL, 0, -1);
}

static void wifi_step(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    head(ctx, r, ST_WIFI, "Connect to Wi-Fi", "Wi-Fi sets the clock by itself and lets you check for updates. "
         "You can also do it later in settings \xC2\xB7 connections.");
    int avail = setup_wifi_ok(), lv = settings_net_bar_level();
    int lp = pn_label_px(), rh = CON ? ui_m()->row_h : 96;
    draw_rrect(r, X0, BODY_Y, W0, rh, CON ? ui_m()->row_r : KB_R_ROW, th->surface);
    kb_wifi(r, th, X0 + 28, BODY_Y + rh / 2 - KB_WIFI_H / 2, avail ? (lv < 0 ? 0 : lv) : KB_WIFI_OFF, 0);
    font_draw_ellipsis(f, r, avail ? settings_net_wifi_summary() : "Wi-Fi is not available right now",
                       X0 + 86, kb_ty(BODY_Y + rh / 2, lp), W0 - 120, lp, FONT_SEMIBOLD, th->text);
    if (!avail) keys(ctx, r, "Next", KEY_PRI, NULL, 0, 0);
    else keys(ctx, r, lv >= 1 ? "Change network" : "Connect to Wi-Fi", lv >= 1 ? KEY_MOD : KEY_PRI,
              lv >= 1 ? "Next" : "Skip for now", lv >= 1 ? KEY_PRI : KEY_MOD, s->sel);
}

static void time_step(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s) {
    int valid = clock_valid();
    const char *sub = !valid ? "The clock isn't set yet. Set the date and time, or connect to Wi-Fi and it sets itself."
                    : clock_source() == CLOCK_SRC_NTP ? "The clock was set from the internet. Check that the time zone is right."
                    : "Check the date, the time and your time zone.";
    head(ctx, r, ST_TIME, "Date & time", sub);
    const sys_prefs_t *p = prefs_get();
    char date[32] = "Not set", hm[16];
    if (valid) {
        static const char *const mon[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        struct tm tm;
        clock_local(&tm);
        snprintf(date, sizeof(date), "%d %s %d", tm.tm_mday, mon[tm.tm_mon % 12], tm.tm_year + 1900);
    }
    clock_hm(hm, sizeof(hm), p->time_24h);
    ctrl_row_t rows[SU_TIME_ROWS] = {
        {"Time zone", clock_tz_offset(p->time_zone), clock_tz_name(p->time_zone), 2, 0, 0},
        {"Date", NULL, date, 2, 0, 0},
        {"Time", NULL, valid ? hm : "Not set", 2, 0, 0},
        {"24-hour clock", NULL, NULL, 1, p->time_24h, 0},
    };
    int rh = CON ? 76 : PNL_ROW_H, pitch = CON ? 82 : PNL_PITCH;
    for (int i = 0; i < SU_TIME_ROWS; ++i) ctrl_row_h(ctx, r, BODY_Y - 12 + i * pitch, rh, &rows[i], s->sel == i);
    keys(ctx, r, "Next", KEY_PRI, NULL, 0, s->sel == SU_TIME_ROWS ? 0 : -1);
}

/* Face buttons as a diamond; `confirm` / `back` are 0 = east (a), 1 = south (b). */
static void pad(app_ctx_t *ctx, SDL_Renderer *r, int cx, int cy, int swap, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    static const int dx[4] = {0, -1, 1, 0}, dy[4] = {-1, 0, 0, 1};   /* x north, y west, a east, b south */
    static const char *const leg[4] = {"x", "y", "a", "b"};
    for (int i = 0; i < 4; ++i) {
        int k = CON ? 46 : 52, bx = cx + dx[i] * k, by = cy + dy[i] * k, lp = CON ? 24 : 20;
        int ok = swap ? i == 3 : i == 2, back = swap ? i == 2 : i == 3;
        foc = kb_row_focused(foc);
        SDL_Color face = ok ? th->accent : back ? th->esc : foc ? th->inv_fg : th->surface_2;
        SDL_Color ink = ok ? th->accent_fg : back ? th->esc_fg : foc ? th->inv_fill : th->text;
        draw_disc(r, bx, by, CON ? 44 : 48, face);
        font_draw_center(f, r, leg[i], bx, kb_ty(by, lp), lp, FONT_BOLD, ink);
    }
}

static void controls_step(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    head(ctx, r, ST_CONTROLS, "Buttons", "Pick the button that confirms. The other one goes back.");
    int cw = (W0 - 32) / 2;
    static const char *const name[2] = {"Standard", "Swapped"};
    static const char *const what[2] = {"A (right) confirms \xC2\xB7 B (bottom) goes back",
                                        "B (bottom) confirms \xC2\xB7 A (right) goes back"};
    int bp = pn_body_px(), h = CON ? card_h(0) - pn_line(bp) - 8 : 270, np = CON ? ui_m()->primary_px : 22, mp = pn_sub_px();
    for (int i = 0; i < 2; ++i) {
        int x = X0 + i * (cw + 32), y = BODY_Y;
        int foc = i == s->sel;
        card(r, th, x, y, cw, h, foc);
        pad(ctx, r, x + cw / 2, y + (CON ? (h - 62) / 2 - 4 : 112), i, foc);
        font_draw(f, r, name[i], x + 24, kb_ty(y + h - (CON ? 56 : 54), np), np, FONT_SEMIBOLD, kb_row_fg(th, foc));
        font_draw_ellipsis(f, r, what[i], x + 24, kb_ty(y + h - 24, mp), cw - 48, mp, FONT_MEDIUM, kb_row_muted(th, foc));
    }
    font_draw_ellipsis(f, r, "Menu opens the control center \xC2\xB7 start opens settings \xC2\xB7 L3 searches",
                       X0, kb_ty(BODY_Y + h + (CON ? 6 + bp : 30), bp), W0, bp, FONT_MEDIUM, th->muted);
    keys(ctx, r, "Next", KEY_PRI, NULL, 0, -1);
}

static void done_step(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s) {
    head(ctx, r, ST_DONE, "You're all set", "Change any of this later in settings.");
    char theme[24];
    kb_copy(theme, sizeof(theme), app_theme(ctx)->name);
    ctrl_row_t rows[5] = {
        {"Interface", NULL, prefs_get()->ui_mode ? "Modern UI" : "Console UI", 0, 0, 0},
        {"Theme", NULL, theme, 0, 0, 0},
        {"Wi-Fi", NULL, setup_wifi_ok() ? settings_net_wifi_summary() : "Not available", 0, 0, 0},
        {"Time zone", NULL, clock_tz_name(prefs_get()->time_zone), 0, 0, 0},
        {"Buttons", NULL, s->swap ? "B confirms (swapped)" : "A confirms (standard)", 0, 0, 0},
    };
    int rh = CON ? 64 : PNL_ROW_H, pitch = CON ? 68 : PNL_PITCH;
    for (int i = 0; i < 5; ++i) ctrl_row_h(ctx, r, BODY_Y - 12 + i * pitch, rh, &rows[i], 0);
    keys(ctx, r, "Start using PocketOS", KEY_PRI, NULL, 0, 0);
}

void setup_draw_step(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s) {
    draw_rect(r, 0, TOPBAR_H, SCREEN_W, KB_CONTENT_H - TOPBAR_H, app_theme(ctx)->bg);
    switch (s->step) {
    case ST_WELCOME:  welcome(ctx, r); break;
    case ST_UI:       ui_step(ctx, r, s); break;
    case ST_THEME:    theme_step(ctx, r, s); break;
    case ST_WIFI:     wifi_step(ctx, r, s); break;
    case ST_TIME:     time_step(ctx, r, s); break;
    case ST_CONTROLS: controls_step(ctx, r, s); break;
    default:          done_step(ctx, r, s); break;
    }
}
