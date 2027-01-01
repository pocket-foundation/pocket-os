/* SPDX-License-Identifier: AGPL-3.0-only */
/* The nine settings categories, all in sight: Console's 3 x 3 tiles with the
 * state in words, Modern's list beside the rows. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_priv.h"
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_screen.h"
#include "core/kb.h"
#include "core/lock.h"
#include "core/motion.h"
#include "core/sprite.h"
#include "core/icon_data.h"
#include "core/ui.h"

#include <stdio.h>

static const int k_icon[SET_CAT_COUNT] = {
    ICON_SUN, ICON_VOL, ICON_WIFI, ICON_GAMES, ICON_CTRL, ICON_BATT, ICON_LOCK, ICON_RECENT, ICON_INFO
};

/* Blue, yellow, green, red and grey only (AGENTS.md, visual taste). */
static SDL_Color cat_color(const theme_t *th, int cat, SDL_Color *ink) {
    *ink = th->danger_fg;
    switch (cat) {
    case CAT_LOOK: case CAT_BUTTONS: return th->fam_blue.a ? th->fam_blue : th->accent;
    case CAT_SOUND: case CAT_TIME:   *ink = th->play_fg; return th->play;
    case CAT_NET: case CAT_POWER:    *ink = th->esc_fg; return th->esc;
    case CAT_APPS:                   return (SDL_Color){0xB8, 0x30, 0x2A, 255};
    default:                         return (SDL_Color){0x6C, 0x70, 0x7C, 255};
    }
}

void set_cat_summary(int cat, char *out, size_t cap) {
    char v[64];
    const int saved = set_row(SID_RESUME)->value;
    switch (cat) {
    case CAT_LOOK:    set_format(set_row(SID_WALLPAPER), v, sizeof(v)); snprintf(out, cap, "Wallpaper: %s", v); break;
    case CAT_SOUND:   set_format(set_row(SID_VOLUME), v, sizeof(v)); snprintf(out, cap, "Volume %s", v); break;
    case CAT_NET:     snprintf(out, cap, "%s", settings_net_wifi_summary()); break;   /* network names keep their case */
    case CAT_APPS:    snprintf(out, cap, "%s", saved == 0 ? "Games carry on" : saved == 1 ? "Games ask first" : "Games start fresh"); break;
    case CAT_BUTTONS:
        if (ui_swap_ab()) snprintf(v, sizeof(v), "B confirms");
        else set_format(set_row(SID_REMAP), v, sizeof(v));
        snprintf(out, cap, "%s", v); break;
    case CAT_POWER:
        set_format(set_row(SID_SCREEN_OFF), v, sizeof(v));
        if (set_row(SID_SCREEN_OFF)->value == set_row(SID_SCREEN_OFF)->nopt - 1) snprintf(out, cap, "Screen stays on");
        else snprintf(out, cap, "Off after %s", v);
        break;
    case CAT_LOCK:    snprintf(out, cap, "%s", lock_pin_is_set() ? "Passcode set" : set_row(SID_LOCK)->value ? "Lock screen on" : "Lock screen off"); break;
    case CAT_TIME:    snprintf(out, cap, "%s", set_row(SID_TIME_AUTO)->value ? "Set automatically" : "Set by hand"); break;
    default:
        if (settings_update_waiting()) snprintf(out, cap, "Update waiting");
        else { set_format(set_row(SID_ABOUT), v, sizeof(v)); snprintf(out, cap, "Version %s", v); }
        break;
    }
}

/* px, or the largest smaller size that fits w (at least 16). */
static int fit_px(font_ctx_t *f, const char *s, int px, int style, int w) {
    while (px > 16 && font_measure(f, s, px, style) > w) --px;
    return px;
}

void settings_grid_render(app_ctx_t *ctx, SDL_Renderer *r, int cat) {
    static motion_t mo_x, mo_y;
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const int x0 = 32, gap = 14, top = ui_content_top() + 14, bot = ui_content_bot() - 12;
    const int w = (SCREEN_W - 2 * x0 - 2 * gap) / 3, h = (bot - top - 2 * gap) / 3, ic = 64, pad = 22;
    int np = ui_px(26), sp = ui_px(20), cp = ui_px(18);
    for (int i = 0; i < SET_CAT_COUNT; ++i) kb_row(r, th, x0 + (i % 3) * (w + gap), top + (i / 3) * (h + gap), w, h, 0);
    kb_focus_row(r, th, motion_follow(&mo_x, x0 + (cat % 3) * (w + gap), MO_FOCUS),
                 motion_follow(&mo_y, top + (cat / 3) * (h + gap), MO_FOCUS), w, h);
    int arrived = !motion_running(&mo_x) && !motion_running(&mo_y);
    for (int i = 0; i < SET_CAT_COUNT; ++i) {
        int x = x0 + (i % 3) * (w + gap), y = top + (i / 3) * (h + gap), foc = i == cat && arrived, inv = kb_row_focused(foc);
        SDL_Color ink, face = cat_color(th, i, &ink);
        draw_rrect(r, x + pad, y + pad, ic, ic, 18, face);
        sprite_icon(r, k_icon[i], 34, x + pad + ic / 2, y + pad + ic / 2, ink);
        SDL_Color mark = inv ? th->accent : th->accent_ink;
        int n = set_changed_in(i), up = i == CAT_SYSTEM && settings_update_waiting();
        if (n || up) {
            char s[24];
            if (up) snprintf(s, sizeof(s), "Update");
            else snprintf(s, sizeof(s), "%d changed", n);
            int sw = font_draw_right(f, r, s, x + w - pad, kb_ty(y + 40, cp), cp, FONT_SEMIBOLD, kb_row_muted(th, foc));
            draw_disc(r, x + w - pad - sw - 14, y + 41, 12, mark);
        }
        char sum[96];
        set_cat_summary(i, sum, sizeof(sum));
        int px = fit_px(f, g_cat_names[i], np, FONT_BOLD, w - 2 * pad);
        font_draw(f, r, g_cat_names[i], x + pad, kb_ty(y + h - 64, px), px, FONT_BOLD, kb_row_fg(th, foc));
        font_draw_ellipsis(f, r, sum, x + pad, kb_ty(y + h - 30, sp), w - 2 * pad, sp, FONT_MEDIUM, kb_row_muted(th, foc));
    }
}

void settings_rail_render(app_ctx_t *ctx, SDL_Renderer *r, int cat, int focused) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const int x = 32, w = 280, h = 62;
    for (int i = 0; i < SET_CAT_COUNT; ++i) {
        int y = 84 + i * 66, cy = y + h / 2, foc = i == cat && focused;
        if (foc) kb_focus_row(r, th, x, y, w, h);
        else if (i == cat) kb_selected_row(r, th, x, y, w, h);
        sprite_icon(r, k_icon[i], 24, x + 32, cy, kb_row_fg(th, foc));
        int lw = font_draw_ellipsis(f, r, g_cat_names[i], x + 60, kb_ty(cy, 20), w - 60 - 30, 20, FONT_SEMIBOLD, kb_row_fg(th, foc));
        if (set_changed_in(i) || (i == CAT_SYSTEM && settings_update_waiting()))
            draw_disc(r, x + 60 + lw + 16, cy + 1, 10, kb_row_focused(foc) ? th->accent : th->accent_ink);
    }
}
