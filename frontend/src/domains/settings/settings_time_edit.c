/* SPDX-License-Identifier: AGPL-3.0-only */
/* Date / time editor and time zone list: modal panels over settings ->
 * date & time (docs/date-time.md). Up/Down change the focused field (the main
 * loop's hold-to-repeat makes long runs quick), Left/Right move between fields,
 * A saves, B cancels. Saving the date goes on to the time (one row for both)
 * and turns "set by itself" off. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_priv.h"
#include "core/ui.h"
#include "core/clock.h"
#include "core/kb.h"
#include "core/prefs.h"
#include "core/sys_hw.h"
#include "core/kb_form.h"
#include "domains/settings/settings_dots.h"
#include "core/dots.h"
#include "domains/settings/settings_ui.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define EY 190
#define EW 600
#define EH 330
#define TX 212
#define TY 96
#define TW 600
#define TH 600
#define TROWS (tz_rows())   /* 7 modern; console: what fits the full panel */
#define TPITCH 72

static int g_mode;          /* TE_* */
static int g_f[3], g_nf, g_field;
static int g_tz_sel, g_tz_top;
static int tz_rows(void) { return ui_console() ? ui_rows_fit(PNL_H - PNL_HEAD - 16, PNL_ROW_H, ui_m()->row_gap) : 7; }
static int g_chain;         /* date saved: time comes next */
static int g_have_date, g_date[3];   /* that saved date (the helper may still be setting it) */

static const char *const k_mon[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

/* Seed for an unset clock: the build date at 12:00 (never 1970). */
static void seed(struct tm *tm) {
    memset(tm, 0, sizeof(*tm));
    char m[4] = "";
    int d = 1, y = 2026;
    sscanf(__DATE__, "%3s %d %d", m, &d, &y);
    static const char *const en = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char *p = strstr(en, m);
    tm->tm_mon = (p && m[0]) ? (int)(p - en) / 3 : 0;
    tm->tm_mday = d;
    tm->tm_year = (y < 2025 ? 2025 : y) - 1900;
    tm->tm_hour = 12;
}

static void base(struct tm *tm) {
    if (clock_valid()) clock_local(tm); else seed(tm);
    if (g_have_date) { tm->tm_year = g_date[0] - 1900; tm->tm_mon = g_date[1] - 1; tm->tm_mday = g_date[2]; }
}

static int days_in(int y, int m) {
    static const int d[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return d[(m - 1) % 12] + (m == 2 && leap);
}

void settings_time_open(int mode) {
    struct tm tm;
    if (mode != TE_TIME) g_have_date = 0;
    base(&tm);
    g_mode = mode;
    g_field = 0;
    if (mode == TE_DATE) { g_f[0] = tm.tm_year + 1900; g_f[1] = tm.tm_mon + 1; g_f[2] = tm.tm_mday; g_nf = 3; }
    else if (mode == TE_TIME) { g_f[0] = tm.tm_hour; g_f[1] = tm.tm_min; g_nf = 2; }
    else {
        g_tz_sel = prefs_get()->time_zone;
        g_tz_top = g_tz_sel - TROWS / 2;
        if (g_tz_top > CLOCK_TZ_COUNT - TROWS) g_tz_top = CLOCK_TZ_COUNT - TROWS;
        if (g_tz_top < 0) g_tz_top = 0;
    }
}

int settings_time_is_open(void) { return g_mode != TE_NONE; }

static void field_step(int dir) {
    int lo = 0, hi = 0, *v = &g_f[g_field];
    if (g_mode == TE_DATE) {
        if (g_field == 0) { lo = 2025; hi = 2099; }
        else if (g_field == 1) { lo = 1; hi = 12; }
        else { lo = 1; hi = days_in(g_f[0], g_f[1]); }
    } else { lo = 0; hi = g_field == 0 ? 23 : 59; }
    *v += dir;
    if (*v > hi) *v = lo;
    if (*v < lo) *v = hi;
    if (g_mode == TE_DATE && g_f[2] > days_in(g_f[0], g_f[1])) g_f[2] = days_in(g_f[0], g_f[1]);
}

static void save(app_ctx_t *ctx) {
    int mode = g_mode;
    struct tm tm;
    base(&tm);
    if (mode == TE_DATE) { tm.tm_year = g_f[0] - 1900; tm.tm_mon = g_f[1] - 1; tm.tm_mday = g_f[2]; }
    else { tm.tm_hour = g_f[0]; tm.tm_min = g_f[1]; tm.tm_sec = 0; }
    tm.tm_isdst = -1;
    time_t t = mktime(&tm);
    g_mode = TE_NONE;
    if (t == (time_t)-1 || clock_set(t) != 0) { shell_toast(ctx, "Couldn't set the clock", 1); return; }
    set_time_auto_off();
    if (mode == TE_DATE) {   /* one row for both: go straight on to the time */
        g_date[0] = g_f[0]; g_date[1] = g_f[1]; g_date[2] = g_f[2];
        settings_time_open(TE_TIME);
        g_have_date = 1;
        g_chain = 1;
        return;
    }
    g_have_date = 0;
    g_chain = 0;
}

void settings_time_on_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_BACK || act == ACT_QUICK) { g_mode = TE_NONE; g_have_date = 0; g_chain = 0; return; }
    if (g_mode == TE_TZ) {
        ui_list_nav(act, &g_tz_sel, CLOCK_TZ_COUNT, TROWS);
        ui_scroll_follow(&g_tz_top, g_tz_sel, TROWS, CLOCK_TZ_COUNT);
        if (act == ACT_CONFIRM) {
            sys_prefs_t p = *prefs_get();
            p.time_zone = g_tz_sel;
            sys_hw_prefs_save(&p);
            clock_apply_tz(g_tz_sel, 1);
            g_mode = TE_NONE;
        }
        return;
    }
    if (act == ACT_LEFT && g_field > 0) --g_field;
    else if (act == ACT_RIGHT && g_field < g_nf - 1) ++g_field;
    else if (act == ACT_UP) field_step(+1);
    else if (act == ACT_DOWN) field_step(-1);
    else if (act == ACT_CONFIRM) save(ctx);
}

const char *settings_time_hint(void) {
    if (g_mode == TE_TZ) return "[Up/Down] Choose  [Left/Right] Page  [A] Set  [B] Cancel";
    if (g_mode != TE_NONE) return "[Up/Down] Change  [Left/Right] Field  [A] Save  [B] Cancel";
    return NULL;
}

static void render_tz(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), dots = ui_dots();
    int tx = con ? PNL_X : TX, ty = con ? PNL_Y : TY, tw = con ? PNL_W : TW, thh = con ? PNL_H : TH;
    int hy = ty + (dots ? 40 : con ? 50 : 44), tp = con ? pn_title_px() : 24, np = con ? pn_sub_px() : 16;
    int rh = con ? PNL_ROW_H : 64, pitch = con ? PNL_PITCH : TPITCH, y0 = con ? PNL_LIST_Y : TY + 84;
    int lp = con ? pn_label_px() : 20, vp = con ? pn_value_px() : 18, in = dots ? 12 : con ? 16 : 12;
    if (dots) settings_dots_page(ctx, r, "Time zone", NULL);
    else kb_panel(r, th, tx, ty, tw, thh);
    if (!dots) font_draw(f, r, "Time zone", tx + 28, kb_ty(hy, tp), tp, FONT_SEMIBOLD, th->text);
    char pos[24];
    snprintf(pos, sizeof(pos), "%d / %d", g_tz_sel + 1, CLOCK_TZ_COUNT);
    font_draw_tnum_right(f, r, pos, tx + tw - 28, kb_ty(hy, np), np, FONT_MEDIUM, th->muted);
    int cur = prefs_get()->time_zone;
    for (int i = 0; i < TROWS && g_tz_top + i < CLOCK_TZ_COUNT; ++i) {
        int z = g_tz_top + i, ry = y0 + i * pitch, cy = ry + rh / 2, foc = (z == g_tz_sel);
        if (dots) settings_dots_plate(r, th, tx + in, ry, tw - 2 * in, rh, foc);
        else kb_list_row(r, th, tx + in, ry, tw - 2 * in, rh, foc);
        int inv = kb_row_focused(foc), mk = con ? 18 : 14;
        if (z == cur) kb_marker(r, tx + (con ? 40 : 28), cy - mk / 2, mk, inv ? th->inv_fg : th->accent);
        const char *off = clock_tz_offset(z);
        int rx = tx + tw - (con ? 40 : 28), nx = tx + (con ? 76 : 54);
        int ow = font_draw_tnum_right(f, r, off, rx, kb_ty(cy, vp), vp, FONT_MEDIUM, kb_row_muted(th, foc));
        font_draw_ellipsis(f, r, clock_tz_name(z), nx, kb_ty(cy, lp), rx - nx - ow - 16, lp,
                           FONT_SEMIBOLD, kb_row_fg(th, foc));
    }
}

static void fmt_field(int i, char *out, size_t cap, int h24) {
    if (g_mode == TE_DATE && i == 0) snprintf(out, cap, "%04d", g_f[0]);
    else if (g_mode == TE_TIME && i == 0 && !h24) snprintf(out, cap, "%d %s", (g_f[0] + 11) % 12 + 1, g_f[0] < 12 ? "am" : "pm");
    else snprintf(out, cap, "%02d", g_f[i]);
}

/* The new look: a page with one large tile per part, the numbers in dots. */
static void render_tiles(app_ctx_t *ctx, SDL_Renderer *r) {
    static const char *const dl[3] = {"Year", "", "Day"}, *const tl[2] = {"Hour", "Minute"};
    const theme_t *th = app_theme(ctx);
    int h24 = prefs_get()->time_24h, date = g_mode == TE_DATE, x = 6, h = 400, y = 82, lp = ui_px(22), bp = pn_body_px();
    settings_dots_page(ctx, r, date ? "Set date" : "Set time", clock_tz_name(prefs_get()->time_zone));
    for (int i = 0; i < g_nf; ++i) {
        int w = date ? (i ? 280 : 436) : 502, foc = kb_row_focused(i == g_field), cx = x + w / 2;
        float p = date ? 15 : 21;
        SDL_Color fg = foc ? th->inv_fg : th->text;
        draw_rrect(r, x, y, w, h, 20, foc ? th->inv_fill : th->surface);
        char v[16], *sp;
        fmt_field(i, v, sizeof(v), h24);
        const char *lbl = date ? (i == 1 ? k_mon[(g_f[1] + 11) % 12] : dl[i]) : tl[i];
        if ((sp = strchr(v, ' '))) { *sp = '\0'; lbl = g_f[0] < 12 ? "Hour, am" : "Hour, pm"; }
        dots_text(r, v, cx, y + h / 2 - 24 - (int)(3.5f * p), p, fg, DOTS_CENTER);
        font_draw_center(app_font(ctx), r, lbl, cx, kb_ty(y + h - 54, lp), lp, FONT_MEDIUM, foc ? th->inv_muted : th->muted);
        if (foc) {
            draw_tri(r, (float)cx - 12, (float)y + 38, (float)cx + 12, (float)y + 38, (float)cx, (float)y + 25, fg);
            draw_tri(r, (float)cx - 12, (float)(y + h) - 32, (float)cx + 12, (float)(y + h) - 32, (float)cx, (float)(y + h) - 19, fg);
        }
        x += w + 8;
    }
    char day[40] = "";
    if (date) {
        struct tm tm = {.tm_year = g_f[0] - 1900, .tm_mon = g_f[1] - 1, .tm_mday = g_f[2], .tm_hour = 12, .tm_isdst = -1};
        mktime(&tm);
        strftime(day, sizeof(day), "%A %d %B %Y", &tm);
    } else if (g_chain) snprintf(day, sizeof(day), "The date is saved, now the time");
    font_draw_center(app_font(ctx), r, day, SCREEN_W / 2, kb_ty(y + h + 60, bp), bp, FONT_MEDIUM, th->muted);
}

void settings_time_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (g_mode == TE_NONE) return;
    if (g_mode == TE_TZ) { render_tz(ctx, r); return; }
    if (ui_dots()) { render_tiles(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int h24 = prefs_get()->time_24h, con = ui_console();
    int ew = con ? 800 : EW, ex = (SCREEN_W - ew) / 2, ey = con ? 140 : EY, eh = con ? 430 : EH;
    int tp = con ? pn_title_px() : 24, bp = con ? pn_body_px() : 18, vp = con ? ui_px(44) : 30, lp = con ? pn_sub_px() : 16;
    kb_panel(r, th, ex, ey, ew, eh);
    font_draw(f, r, g_mode == TE_DATE ? "Set date" : "Set time", ex + 28, kb_ty(ey + (con ? 52 : 44), tp), tp, FONT_SEMIBOLD, th->text);
    char zl[64];
    snprintf(zl, sizeof(zl), "Time zone \xC2\xB7 %s", clock_tz_name(prefs_get()->time_zone));
    font_draw_ellipsis(f, r, zl, ex + 28, kb_ty(ey + (con ? 94 : 78), bp), ew - 56, bp,
                       FONT_MEDIUM, th->muted);
    static const char *const dl[3] = {"Year", "Month", "Day"}, *const tl[2] = {"Hour", "Minute"};
    int kw[3] = {160, 120, 120}, gap = 24, kh = 110, ky = ey + 112, tot = 0;
    if (con) { kw[0] = 210; kw[1] = 200; kw[2] = 150; kh = 150; ky = ey + 130; gap = 28; }
    if (g_mode == TE_TIME) { kw[0] = con ? 200 : 140; kw[1] = con ? 200 : 140; }
    for (int i = 0; i < g_nf; ++i) tot += kw[i] + (i ? gap : 0);
    int x = ex + (ew - tot) / 2, ar = con ? 11 : 8, ai = con ? 28 : 22, at = con ? 16 : 13;
    for (int i = 0; i < g_nf; ++i) {
        int foc = (i == g_field), cx = x + kw[i] / 2;
        SDL_Color fg = kb_key(r, th, x, ky, kw[i], kh, KEY_MOD, foc);
        char v[16];
        fmt_field(i, v, sizeof(v), h24);
        font_draw_center(f, r, v, cx, kb_ty(ky + kh / 2, vp), vp, FONT_SEMIBOLD, fg);
        if (foc) {   /* Up/Down cue inside the focused key */
            draw_tri(r, (float)cx - ar, (float)ky + ai, (float)cx + ar, (float)ky + ai, (float)cx, (float)ky + at, fg);
            draw_tri(r, (float)cx - ar, (float)(ky + kh) - ai, (float)cx + ar, (float)(ky + kh) - ai, (float)cx, (float)(ky + kh) - at, fg);
        }
        const char *lbl = g_mode == TE_DATE ? dl[i] : tl[i];
        char lb[24];
        if (g_mode == TE_DATE && i == 1) snprintf(lb, sizeof(lb), "Month \xC2\xB7 %s", k_mon[(g_f[1] + 11) % 12]);
        else snprintf(lb, sizeof(lb), "%s", lbl);
        font_draw_center(f, r, lb, cx, kb_ty(ky + kh + (con ? 34 : 26), lp), lp, FONT_MEDIUM, foc ? th->text : th->muted);
        x += kw[i] + gap;
    }
    int fy = ey + eh - (con ? 44 : 34);
    if (g_mode == TE_DATE) {   /* weekday preview, so a wrong day is easy to spot */
        struct tm tm;
        memset(&tm, 0, sizeof(tm));
        tm.tm_year = g_f[0] - 1900; tm.tm_mon = g_f[1] - 1; tm.tm_mday = g_f[2]; tm.tm_hour = 12; tm.tm_isdst = -1;
        mktime(&tm);
        char raw[40], low[40];
        strftime(raw, sizeof(raw), "%A %d %B %Y", &tm);
        kb_copy(low, sizeof(low), raw);
        font_draw_center(f, r, low, ex + ew / 2, kb_ty(fy, bp), bp, FONT_MEDIUM, th->muted);
    } else if (g_chain) {
        font_draw_center(f, r, "Date saved \xC2\xB7 now the time", ex + ew / 2, kb_ty(fy, bp), bp,
                         FONT_MEDIUM, th->muted);
    }
}
