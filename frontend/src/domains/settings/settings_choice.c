/* SPDX-License-Identifier: AGPL-3.0-only */
/* Every choice of a setting on a sheet of its own (A on the row), with one line
 * of meaning each and a check on the one in use. Nothing changes until A. */
#include "domains/settings/settings_priv.h"
#include "core/dots.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/ui.h"

static setting_item_t *g_it;
static int g_sel, g_first;
static kb_slide_t g_slide;

void settings_choice_open(setting_item_t *it) {
    if (it->nopt <= 0) return;
    g_it = it;
    g_sel = it->value >= 0 && it->value < it->nopt ? it->value : 0;
    g_first = 0;
    kb_slide_jump(&g_slide);
}

int settings_choice_is_open(void) { return g_it != NULL; }

void settings_choice_on_action(app_ctx_t *ctx, input_action_t act) {
    setting_item_t *it = g_it;
    if (ui_list_nav(act, &g_sel, it->nopt, 5)) return;
    if (act == ACT_BACK || act == ACT_QUICK) g_it = NULL;
    else if (act == ACT_CONFIRM) {
        g_it = NULL;
        if (g_sel != it->value) set_pick(ctx, it, g_sel);
    }
}

const char *settings_choice_hint(void) { return g_it ? "[Up/Down] Choose  [A] Use  [B] Cancel" : NULL; }

void settings_choice_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!g_it) return;
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), dots = ui_dots(), n = g_it->nopt, notes = 0;
    for (int i = 0; i < n; ++i) notes |= g_it->opts[i].note != NULL;
    int tp = con ? ui_px(32) : 24, lp = settings_label_px(), np = con ? ui_px(20) : 18;
    int rh = con ? ui_px(dots ? notes ? 76 : 58 : notes ? 88 : 68) : notes ? 72 : 60, gap = con ? 8 : 4, pitch = rh + gap;
    int w = con ? 860 : 700, head = con ? 88 : 76, foot = con ? 20 : 16;
    int fit = (KB_CONTENT_H - TOPBAR_H - 20 - head - foot + gap) / pitch, vis = n < fit ? n : fit;
    int h = head + vis * pitch - gap + foot, x = ui_centre_x(w), y = ui_centre_y(h), rx = x + 16, rw = w - 32, ly = y + head;
    ui_scroll_follow(&g_first, g_sel, vis, n);
    kb_panel(r, th, x, y, w, h);
    font_draw_ellipsis(f, r, g_it->label, x + 36, kb_ty(y + head / 2 + 2, tp), w - 72, tp, FONT_SEMIBOLD, th->text);
    if (con && !dots) for (int i = 0; i < vis; ++i) kb_list_row(r, th, rx, ly + i * pitch, rw, rh, 0);
    kb_focus_slide(r, th, &g_slide, rx, ly + (g_sel - g_first) * pitch, rw, rh);
    for (int i = 0; i < vis; ++i) {
        int k = g_first + i, foc = k == g_sel, cy = ly + i * pitch + rh / 2, tw = rw - 40 - 56;
        const set_opt_t *o = &g_it->opts[k];
        int l1 = o->note ? cy - np * 6 / 10 - 2 : cy, l2 = cy + lp * 6 / 10 + 2;
        font_draw_ellipsis(f, r, o->label, rx + 20, kb_ty(l1, lp), tw, lp, FONT_SEMIBOLD, kb_row_fg(th, foc));
        if (o->note) font_draw_ellipsis(f, r, o->note, rx + 20, kb_ty(l2, np), tw, np, FONT_MEDIUM, kb_row_muted(th, foc));
        if (k == g_it->value && dots) dots_pic(r, "tick", rx + rw - 38, cy, 3, kb_row_fg(th, foc), DOTS_CENTER);
        else if (k == g_it->value) kb_check(r, rx + rw - 38, cy, 28, kb_row_focused(foc) ? th->inv_fg : th->accent_ink);
    }
    if (vis < n) {   /* more than fit: where we are */
        int lh = vis * pitch - gap, bar = lh * vis / n;
        draw_rrect(r, x + w - 12, ly, 6, lh, 3, th->track);
        draw_rrect(r, x + w - 12, ly + lh * g_first / n, 6, bar, 3, th->muted);
    }
}
