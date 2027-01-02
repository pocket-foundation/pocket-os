/* SPDX-License-Identifier: AGPL-3.0-only */
/* What one settings row shows, both interfaces: the name, and its control at
 * the right edge (con): a switch, a level, the value in words with arrows, or a
 * page's arrow. A changed value has a dot and full ink. */
#include "domains/settings/settings_priv.h"
#include "domains/settings/settings_dots.h"
#include "core/dots.h"
#include "domains/settings/settings_screen.h"
#include "core/kb.h"
#include "core/moves.h"
#include "core/ui.h"

#include <stdio.h>

#define DOT 12

typedef struct { app_ctx_t *ctx; SDL_Renderer *r; const theme_t *th; font_ctx_t *f; int cy, foc, px; SDL_Color ink; } ctl_t;

/* Arrow: tip at x, pointing left (dir -1) or right (+1). */
static void arrow(const ctl_t *c, int x, int dir) {
    if (ui_dots()) { settings_dots_arrow(c->r, x, c->cy, dir, c->ink); return; }
    int a = c->px >= 22 ? 9 : 6;
    float b = (float)(x - dir * (a + 1));
    draw_tri(c->r, b, (float)(c->cy - a), b, (float)(c->cy + a), (float)x, (float)c->cy, c->ink);
}

static int dot(const ctl_t *c, int right) {
    draw_disc(c->r, right - DOT / 2, c->cy, DOT, ui_dots() ? DOTS_LIVE : kb_row_focused(c->foc) ? c->th->accent : c->th->accent_ink);
    return right - DOT;
}

static int level(const ctl_t *c, const setting_item_t *it, int rx) {
    char s[16];
    set_format(it, s, sizeof(s));
    int inv = kb_row_focused(c->foc), max = set_level_max(it), v = 0;
    SDL_Color ink = kb_row_fg(c->th, c->foc);
    sscanf(s, "%d", &v);
    if (ui_dots()) return settings_dots_level(c->ctx, c->r, MV_M_ROW + it->id, v, max, s, rx, c->cy, c->foc);
    font_draw_tnum_right(c->f, c->r, s, rx, kb_ty(c->cy, c->px), c->px, FONT_SEMIBOLD, ink);
    int bw = 240, bx = rx - font_measure_tnum(c->f, "100", c->px, FONT_SEMIBOLD) - 24 - bw;
    int fill = max > 0 ? bw * v / max : 0;
    draw_rrect(c->r, bx, c->cy - 6, bw, 12, 6, inv ? c->th->inv_muted : c->th->track);
    if (fill > 0) draw_rrect(c->r, bx, c->cy - 6, fill < 12 ? 12 : fill, 12, 6, ink);
    return bx;
}

static int toggle(const ctl_t *c, const setting_item_t *it, int rx) {
    if (ui_dots()) return settings_dots_switch(c->ctx, c->r, MV_M_ROW + it->id, it->value, rx, c->cy, c->foc);
    int tw = kb_toggle_w(), th = kb_toggle_h();
    kb_toggle(c->r, c->th, rx - tw, c->cy - th / 2, it->value);
    rx -= tw + 14;
    return rx - font_draw_right(c->f, c->r, it->value ? "On" : "Off", rx, kb_ty(c->cy, c->px), c->px, FONT_SEMIBOLD, c->ink);
}

/* Words, at most maxw wide, with the arrows of its kind. Returns the left edge. */
static int words(const ctl_t *c, const set_line_t *ln, int rx, int maxw) {
    const setting_item_t *it = ln->it;
    char s[64];
    int a = 2 * (c->px >= 22 ? 9 : 6) + 10, left = rx - maxw;
    int page = !ln->right && it->kind == KIND_PAGE && !set_is_inert(it);
    int step = !ln->right && it->kind == KIND_CHOICE && kb_row_focused(c->foc) && !set_is_inert(it);
    if (ln->right) snprintf(s, sizeof(s), "%s", ln->right);
    else set_format(it, s, sizeof(s));
    if (page || step) { arrow(c, rx, 1); rx -= a; }
    if (step) left += a;
    if (s[0]) {
        int w = font_measure(c->f, s, c->px, ui_dots() ? FONT_MEDIUM : FONT_SEMIBOLD);
        if (w > rx - left) w = rx - left;
        font_draw_ellipsis(c->f, c->r, s, rx - w, kb_ty(c->cy, c->px), w + 1, c->px, ui_dots() ? FONT_MEDIUM : FONT_SEMIBOLD, c->ink);
        rx -= w;
        if (!ln->right && it->id == SID_LIGHTS) rx -= 16 + set_lights_swatches(c->r, c->ctx, it->value, rx - 16, c->cy, ui_console() ? 18 : 16);
    }
    if (step) { rx -= a; arrow(c, rx + 6, -1); }
    return rx;
}

void set_line_draw(app_ctx_t *ctx, SDL_Renderer *r, const set_line_t *ln, int x, int y, int w, int h, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const setting_item_t *it = ln->it;
    int pad = ui_dots() ? 18 : ui_console() ? 24 : 20, lp = settings_label_px(), changed = !ln->right && set_changed(it), inert = set_is_inert(it);
    ctl_t c = {ctx, r, th, f, y + h / 2, foc, settings_value_px(), changed ? kb_row_fg(th, foc) : kb_row_muted(th, foc)};
    int lw = font_measure(f, it->label, lp, FONT_SEMIBOLD), rx = x + w - pad, left;
    int room = w - 2 * pad - lw - 24 - (changed ? DOT + 10 : 0);
    if (room < 120) room = 120;
    if (!ln->right && it->kind == KIND_LEVEL) left = level(&c, it, rx);
    else if (!ln->right && it->kind == KIND_TOGGLE) left = toggle(&c, it, rx);
    else left = words(&c, ln, rx, room);
    if (changed) left = dot(&c, left - 10);
    int lx = x + pad;
    lw = font_draw_ellipsis(f, r, it->label, lx, kb_ty(c.cy, lp), left - 16 - lx, lp, FONT_SEMIBOLD,
                            inert ? kb_row_muted(th, foc) : kb_row_fg(th, foc));
    if (it->id == SID_UPDATES && settings_update_waiting())   /* an update waits */
        draw_disc(r, lx + lw + 16, c.cy + 1, DOT, ui_dots() ? DOTS_LIVE : kb_row_focused(foc) ? th->inv_fg : th->accent_ink);
}
