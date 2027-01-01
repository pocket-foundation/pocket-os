/* SPDX-License-Identifier: AGPL-3.0-only */
/* Control Center rendering (layout and input: control_center.c). One drawing for
 * both interfaces, sizes from ui_m(). Calm rules: one surface per item, no
 * outlines, one ink; a switch that is on shows it by the colour of its round
 * icon, so it reads the same with the focus plate on it. */
#include "shell/shell_dots.h"
#include "domains/media/media_session.h"
#include "domains/settings/settings_net.h"
#include "core/clock.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/prof.h"
#include "core/ui.h"
#include "core/prefs.h"
#include "core/sprite.h"
#include "core/sys_hw.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define INSET 16   /* icon disc: from the item's left edge, every item */

static int disc(void) { return ui_console() ? 44 : 40; }

/* A tone of the surface it lies on: 1/6 of the ink over the fill. */
static SDL_Color tone(const theme_t *th, int inv) {
    if (!inv) return th->surface_2;
    SDL_Color p = th->inv_fill, i = th->inv_fg;
    return (SDL_Color){(Uint8)((p.r * 5 + i.r) / 6), (Uint8)((p.g * 5 + i.g) / 6), (Uint8)((p.b * 5 + i.b) / 6), 255};
}

/* The round icon: accent = on. */
static void icon_disc(SDL_Renderer *r, const theme_t *th, int icon, int x, int cy, int on, int inv, SDL_Color ink) {
    int d = disc();
    draw_disc(r, x + d / 2, cy, d, on ? th->accent : tone(th, inv));
    sprite_icon(r, icon, ui_console() ? 28 : 24, x + d / 2, cy, on ? th->accent_fg : ink);
}

static void slider(app_ctx_t *ctx, SDL_Renderer *r, int it, int icon, int value, double frac) {
    const theme_t *th = app_theme(ctx);
    SDL_Rect q = cc_rect(it);
    int foc = ctx->quick_sel == it, inv = kb_row_focused(foc), cy = q.y + q.h / 2, px = ui_console() ? ui_m()->secondary_px : 20;
    SDL_Color fg = kb_row_fg(th, foc);
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", value);
    sprite_icon(r, icon, 28, q.x + INSET + disc() / 2, cy, fg);
    int vx = q.x + q.w - 22, bx = q.x + INSET + disc() + 14, bw = vx - font_measure_tnum(ctx->font, "100", px, FONT_SEMIBOLD) - 16 - bx;
    kb_bar(r, bx, cy - 6, bw, 12, frac, tone(th, inv), fg);
    font_draw_tnum_right(ctx->font, r, buf, vx, kb_ty(cy, px), px, FONT_SEMIBOLD, fg);
}

/* A switch: its round icon on top, name and state under it. */
static void tile(app_ctx_t *ctx, SDL_Renderer *r, int it, int icon, const char *label, const char *state, int on, int enabled) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = ctx->font;
    SDL_Rect q = cc_rect(it);
    int foc = ctx->quick_sel == it, con = ui_console(), lp = con ? ui_m()->secondary_px : 20, sp = con ? ui_m()->meta_px : 16;
    SDL_Color fg = enabled ? kb_row_fg(th, foc) : kb_row_muted(th, foc), mu = kb_row_muted(th, foc);
    int x = q.x + INSET + 2, w = q.w - 2 * INSET - 2, block;
    if (lp > 27) lp = 27;
    if (sp > 22) sp = 22;
    while (lp > 16 && font_measure(f, label, lp, FONT_SEMIBOLD) > w) lp--;   /* "do not disturb" fits */
    block = lp + 5 + sp;
    int by = q.y + q.h - 14 - block, dy = q.y + (by - q.y) / 2 + 2;
    icon_disc(r, th, icon, q.x + INSET, dy, on, kb_row_focused(foc), fg);
    font_draw_ellipsis(f, r, label, x, by, w, lp, FONT_SEMIBOLD, fg);
    font_draw_ellipsis(f, r, state, x, by + lp + 5, w, sp, FONT_MEDIUM, mu);
}

/* The time and date left, the battery right: no title, the hint bar names the panel. */
static void header(app_ctx_t *ctx, SDL_Renderer *r, int brief) {
    const theme_t *th = app_theme(ctx);
    const ui_metrics_t *m = ui_m();
    font_ctx_t *f = ctx->font;
    SDL_Rect p = cc_panel_rect(), c = cc_col_rect(0), rc = cc_col_rect(1);
    int cy = (p.y + c.y) / 2 + 2, hp = m->heading_px < 36 ? m->heading_px : 36, sp = m->secondary_px < 26 ? m->secondary_px : 26;
    if (!brief) {
        char hm[16] = "Control center", raw[32] = "", day[32];
        if (clock_valid()) {
            struct tm tmv;
            clock_local(&tmv);
            clock_hm(hm, sizeof(hm), prefs_get()->time_24h);
            strftime(raw, sizeof(raw), "%a %d %b", &tmv);
        }
        kb_copy(day, sizeof(day), raw);
        int x = c.x + 4, ty = kb_ty(cy, hp);
        x += font_draw_tnum(f, r, hm, x, ty, hp, FONT_SEMIBOLD, th->text) + 14;
        font_draw(f, r, day, x, ty + hp - sp, sp, FONT_MEDIUM, th->muted);   /* one baseline */
    }
    int batt = -1, chg = 0, rx = rc.x + rc.w - 4;
    sys_hw_get_battery(&batt, &chg);
    if (batt < 0) return;
    char pct[16];
    snprintf(pct, sizeof(pct), "%d%%", batt);
    kb_battery(r, th, rx - KB_BATTERY_W, cy - KB_BATTERY_H / 2, batt, chg, th->bg);
    font_draw_tnum_right(f, r, pct, rx - KB_BATTERY_W - 10, kb_ty(cy, sp), sp, FONT_MEDIUM, th->muted);
}

void cc_draw_all(app_ctx_t *ctx, SDL_Renderer *r) {
    static kb_slide_t slide;
    const theme_t *th = app_theme(ctx);
    const audio_mixer_t *mx = media_mixer_get();
    SDL_Rect q = cc_rect(ctx->quick_sel);
    for (int it = 0; it < CC_SHOWN; ++it) {
        SDL_Rect b = cc_rect(it);
        if (b.w > 0 && it != CC_MODE) kb_row(r, th, b.x, b.y, b.w, b.h, 0);   /* that one is only in the new look */
    }
    kb_focus_slide(r, th, &slide, q.x, q.y, q.w, q.h);
    ctx->brightness = sys_hw_get_brightness();
    int mute = sys_hw_speaker_muted(), net = settings_net_available(), dnd = prefs_get()->dnd, kept = notify_count();
    slider(ctx, r, CC_VOL, mute || mx->master_vol == 0 ? ICON_MUTE : ICON_VOL, mx->master_vol,
           (double)mx->master_vol / (mx->max_vol > 0 ? mx->max_vol : 100));
    slider(ctx, r, CC_BRIGHT, ctx->brightness < 50 ? ICON_MOON : ICON_SUN, ctx->brightness, ctx->brightness / 100.0);
    tile(ctx, r, CC_WIFI, ICON_WIFI, "Wi-Fi", settings_net_wifi_tile(), net && settings_net_radio_on(1), net);
    tile(ctx, r, CC_BT, ICON_BT, "Bluetooth", settings_net_bt_tile(), net && settings_net_radio_on(0), net);
    char st[24];
    if (kept > 0) snprintf(st, sizeof(st), "%s \xC2\xB7 %d kept", dnd ? "On" : "Off", kept);
    else snprintf(st, sizeof(st), "%s", dnd ? "On" : "Off");
    tile(ctx, r, CC_DND, ICON_DND, "Do not disturb", st, dnd, 1);
    sleep_timer_label(st, sizeof(st));
    tile(ctx, r, CC_TIMER, ICON_MOON, "Sleep timer", st, strcasecmp(st, "off") != 0, 1);

    q = cc_rect(CC_SETTINGS);
    int foc = ctx->quick_sel == CC_SETTINGS, px = ui_console() ? ui_m()->secondary_px : 20, tx = q.x + INSET + disc() + 14;
    SDL_Color fg = kb_row_fg(th, foc);
    sprite_icon(r, ICON_SETTINGS, 28, q.x + INSET + disc() / 2, q.y + q.h / 2, fg);
    font_draw_ellipsis(ctx->font, r, "Settings", tx, kb_ty(q.y + q.h / 2, px), q.x + q.w - 12 - tx, px, FONT_SEMIBOLD, fg);
    if (shell_art_cc_visible()) shell_art_cc_draw(ctx, r, cc_rect(CC_ART), ctx->quick_sel == CC_ART);
}

/* Open: the panel rises 40 px while the veil fades in (MO_SHEET). Close with
 * B / MENU: the panel drops back while the veil fades (MO_SHEET_OUT). */
static motion_t g_open_mo;
static int      g_was_open;

void cc_open_anim(void) {
    motion_set(&g_open_mo, 0.0f);
    if (ui_dots()) motion_set(&g_open_mo, 1.0f);   /* a page: there at once, it never slides over the hint bar */
    else motion_to(&g_open_mo, 1.0f, MO_SHEET);
    g_was_open = 1;
    cc_backdrop_anim_start();
}
void cc_close_anim(void) { if (ui_dots()) { motion_set(&g_open_mo, 0.0f); return; } motion_set(&g_open_mo, 1.0f); motion_to(&g_open_mo, 0.0f, MO_SHEET_OUT); cc_backdrop_anim_start(); }
int  cc_close_animating(void) { return motion_running(&g_open_mo) && g_open_mo.to == 0.0f; }

/* 0 = closed, 1 = opening or closing (p = progress, dy = panel drop), 2 = at rest. */
int cc_anim_state(float *p, int *dy) {
    float v = motion_get(&g_open_mo);
    if (v < 0) v = 0;
    if (v > 1) v = 1;
    if (p) *p = v;
    if (dy) *dy = (int)(motion_dx(40) * (1.0f - v) + 0.5f);
    if (!g_was_open && !cc_close_animating()) return 0;
    return motion_running(&g_open_mo) ? 1 : 2;
}

/* The panel with its content at rest (dy 0): also drawn into the cached
 * panel for the open / close slide (cc_backdrop.c). */
void cc_panel_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    if (ctx->quick_sel == CC_ART && !shell_art_cc_visible()) ctx->quick_sel = CC_SETTINGS;
    if (!cc_backdrop_panel_kept()) {   /* at rest the empty panel is part of the kept backdrop */
        SDL_Rect pr = cc_panel_rect();
        if (ui_dots()) draw_rect(r, pr.x, pr.y, pr.w, pr.h, th->bg);
        else if (ui_console()) draw_rrect(r, pr.x, pr.y, pr.w, pr.h, ui_m()->panel_r, (SDL_Color){18, 20, 30, 236});
        else kb_panel_box(r, th, pr.x, pr.y, pr.w, pr.h);
        cc_backdrop_keep(ctx, r);
    }
    prof_mark("cc:panel");
    if (ctx->notif_open && ui_dots()) { cc_dots_notes(ctx, r); return; }
    if (ctx->notif_open) { notify_render(ctx, r); return; }
    SDL_Rect left = cc_col_rect(0);
    if (!ui_dots()) header(ctx, r, cc_list_open());
    if (cc_list_open()) {   /* the music list takes the left column up to the panel's top */
        int y = ui_dots() ? left.y : cc_panel_rect().y + 14;
        media_quick_render(ctx, r, (SDL_Rect){left.x, y, left.w, left.y + left.h - y});
    } else if (ui_dots()) cc_dots_draw(ctx, r);
    else cc_draw_all(ctx, r);
    media_card_draw(ctx, r, cc_col_rect(1), cc_list_open());
    prof_mark("cc:tiles");
}

void shell_render_quick_sheet(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ctx->quick_open && !g_was_open) cc_open_anim();
    g_was_open = ctx->quick_open;
    if (!ctx->quick_open) cc_list_close();   /* closed by any road: the list's memory goes */
    if (!ctx->quick_open && !cc_close_animating()) return;
    float p;
    int dy, st = cc_anim_state(&p, &dy);
    prof_mark("cc:start");
    if (st == 1) prof_add("cc:anim", 1);   /* dev profiler: open / close frames */
    if (st == 1 && cc_backdrop_slide(ctx, r, dy)) return;   /* kept panel, slid */
    if (!cc_backdrop_used()) {
        if (st == 2) cc_backdrop_keep_clean(ctx, r);   /* rest refresh: the screen for closing */
        theme_t vt = *app_theme(ctx);
        vt.veil.a = (Uint8)(vt.veil.a * p);
        if (vt.veil.a) kb_veil(r, &vt, 0, 0, SCREEN_W, KB_CONTENT_H);
    }
    prof_mark("cc:veil");
    if (dy) { SDL_Rect vp = {0, dy, SCREEN_W, SCREEN_H}; SDL_RenderSetViewport(r, &vp); }
    cc_panel_draw(ctx, r);
    if (dy) SDL_RenderSetViewport(r, NULL);
    if (st == 1) cc_backdrop_keep_panel(ctx, r, dy);
    prof_mark("cc:strip");
}
