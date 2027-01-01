/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings > look > light colours (docs/ux/customization.md). The user
 * picks a colour template, never a colour per LED. The picker is a modal panel
 * (routed through settings_ctrl.c like the controls panels): 12 templates in
 * two columns, each with a swatch of the device's LED zones. Moving the focus
 * previews the template on the real LEDs (core/leds.c); A keeps it, B puts the
 * saved one back. The swatches are content (lit LEDs on a dark display
 * window), not chrome, so they stay inside the Keybed border budget. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_priv.h"
#include "domains/settings/settings_ctrl.h"
#include "core/ui.h"
#include "core/kb.h"
#include "core/leds.h"
#include "core/prefs.h"
#include "core/sys_hw.h"

#include <stdio.h>

#define L_COLS   2
#define L_ROWS   7
#define L_ROW_H  60
#define L_PITCH  64
#define L_COL_W  (ui_dots() ? 502 : 450)
#define L_GAP    (ui_dots() ? 8 : 12)
#define L_X      (PNL_X + (ui_dots() ? 6 : 24))
#define L_Y      (PNL_Y + 84)

static int g_sel, g_orig;   /* picker positions (leds_template_at), not template indices */

/* ---- rows of look > lights ---- */

void set_lights_apply(int v) { (void)v; leds_refresh(); }

/* Mini device, matching the Brick Pro's real lit zones (confirmed on the device
 * 2026-12-06): the left stick ring, the F1 and F2 keys, and the light on the
 * back (drawn as a bar under the body). The right stick has no LED. d = ring
 * diameter; width = 5 * d. */
static void device(SDL_Renderer *r, const theme_t *th, int x, int y, int d, const unsigned c[LED_ZONES], int off) {
    int w = d * 5, h = d * 2 - d / 4;
    SDL_Color unlit = th->display_line;
    SDL_Color z[LED_ZONES];
    for (int i = 0; i < LED_ZONES; ++i) {
        SDL_Color k = {(Uint8)(c[i] >> 16), (Uint8)(c[i] >> 8), (Uint8)c[i], 255};
        z[i] = (off || c[i] == 0) ? unlit : k;
    }
    draw_rrect(r, x, y, w, h, d / 2, th->display_bg);
    int cy = y + h / 2 - d / 10, lx = x + d + d / 6;
    draw_disc(r, lx, cy, d, z[LED_ZONE_L]);                       /* left stick ring */
    draw_disc(r, lx, cy, d / 2, th->display_bg);
    int k = d / 2 + d / 6, ky = cy - k / 2, kx = x + w - d - k;   /* F1 and F2 keys */
    draw_rrect(r, kx, ky, k, k, k / 4, z[LED_ZONE_F1]);
    draw_rrect(r, kx + k + d / 4, ky, k, k, k / 4, z[LED_ZONE_F2]);
    int bh = d / 5 > 3 ? d / 5 : 3;                               /* back light */
    draw_rrect(r, x + d / 2, y + h - bh - d / 8, w - d, bh, bh / 2, z[LED_ZONE_M]);
}

int set_lights_swatches(SDL_Renderer *r, const app_ctx_t *ctx, int tpl, int rx, int cy, int d) {
    unsigned c[LED_ZONES];
    leds_template_rgb(tpl, prefs_get()->theme_idx, c);
    int w = d * 5, h = d * 2 - d / 4;
    device(r, app_theme(ctx), rx - w, cy - h / 2, d, c, leds_template_is_off(tpl));
    return w;
}

/* ---- picker panel ---- */

void lights_open(void) {
    g_orig = g_sel = leds_template_pos(prefs_get()->led_template);
}

int lights_on_action(app_ctx_t *ctx, input_action_t act) {
    int n = leds_template_count(), col = g_sel / L_ROWS, row = g_sel % L_ROWS, to = g_sel;
    if (act == ACT_BACK || act == ACT_QUICK) { leds_refresh(); return 0; }   /* saved template back */
    if (act == ACT_CONFIRM) {
        set_pick(ctx, set_row(SID_LIGHTS), leds_template_at(g_sel));
        if (g_sel != g_orig) shell_toast(ctx, "Lights changed", 0);
        return 0;
    }
    if (act == ACT_UP && row > 0) to = g_sel - 1;
    else if (act == ACT_DOWN && row < L_ROWS - 1) to = g_sel + 1;
    else if (act == ACT_LEFT && col > 0) to = g_sel - L_ROWS;
    else if (act == ACT_RIGHT && col < L_COLS - 1) to = g_sel + L_ROWS;
    if (to != g_sel && to >= 0 && to < n) { g_sel = to; leds_preview(leds_template_at(g_sel)); }
    return 1;
}

/* Console: taller rows, so fewer fit; the two columns scroll together by row. */
static int g_top;
static int vis_rows(void) {
    if (!ui_console()) return L_ROWS;
    int n = ui_rows_fit(PNL_H - PNL_HEAD - 2 * pn_line(pn_body_px()) - 16, PNL_ROW_H, PNL_PITCH - PNL_ROW_H);
    return n > L_ROWS ? L_ROWS : n;
}

void lights_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    ctrl_panel(ctx, r, "Light colours", "Pick a colour template");
    unsigned c[LED_ZONES];
    int con = ui_console(), vis = vis_rows(), rh = con ? PNL_ROW_H : L_ROW_H, pitch = con ? PNL_PITCH : L_PITCH;
    int ly = con ? PNL_LIST_Y : L_Y, lp = pn_label_px(), sp = pn_sub_px(), row = g_sel % L_ROWS;
    if (!con) g_top = 0;
    else if (row < g_top) g_top = row;
    else if (row >= g_top + vis) g_top = row - vis + 1;
    for (int i = 0; i < leds_template_count() && i < L_COLS * L_ROWS; ++i) {
        int ri = i % L_ROWS - g_top;
        if (ri < 0 || ri >= vis) continue;
        int tpl = leds_template_at(i);
        const led_template_t *t = leds_template(tpl);
        int x = L_X + (i / L_ROWS) * (L_COL_W + L_GAP), y = ly + ri * pitch, cy = y + rh / 2;
        if (con) kb_row(r, th, x, y, L_COL_W, rh, i == g_sel);
        else if (i == g_sel) kb_focus_row(r, th, x, y, L_COL_W, L_ROW_H);
        leds_template_rgb(tpl, prefs_get()->theme_idx, c);
        int d = 20, dw = d * 5;
        device(r, th, x + L_COL_W - 16 - dw, cy - (d * 2 - d / 4) / 2, d, c, leds_template_is_off(tpl));
        int tw = L_COL_W - 20 - dw - 16 - 16;
        int l1 = con ? cy - sp * 6 / 10 - 2 : cy - 12, l2 = con ? cy + lp * 6 / 10 + 2 : cy + 14;
        font_draw_ellipsis(f, r, t->name, x + 20, kb_ty(l1, lp), tw, lp, FONT_SEMIBOLD, kb_row_fg(th, i == g_sel));
        int cur = i == g_orig;
        font_draw_ellipsis(f, r, cur ? "In use" : t->sub, x + 20, kb_ty(l2, sp), tw, sp, FONT_MEDIUM,
                           kb_row_focused(i == g_sel) ? kb_row_muted(th, 1) : (cur ? th->accent_ink : th->muted));
    }
    int bp = pn_body_px();
    font_draw_wrapped(f, r, ui_ab(sys_hw_is_handheld() ? "The LEDs show each template as you move. A keeps it, B puts yours back."
                                                 : "The LEDs show each template as you move on the handheld. A keeps it, B puts yours back."),
                      PNL_X + 32, ly + vis * pitch + 10, PNL_W - 64, bp, con ? pn_line(bp) : 24, FONT_MEDIUM, th->muted);
}

const char *lights_hint(void) { return "[D-Pad] Choose  [A] Use  [B] Cancel"; }
