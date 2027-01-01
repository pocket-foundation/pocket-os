/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/tabbar.h"
#include "core/kb.h"
#include "core/types.h"
#include "core/ui.h"

#include <stdio.h>

/* Keybed text tabs (kb_tabs geometry: 44 px tall, 20 px labels, 6 px gaps,
 * active = inverse key). A count renders as a muted 16 px tabular figure
 * after the label. The L1/R1 chips of the legacy bar live in the hint bar. */

static int tabs_w(font_ctx_t *f, const tabbar_item_t *items, int count, int px, int cpx, int pad) {
    int w = -6;
    for (int i = 0; i < count; ++i) {
        char n[16];
        w += font_measure(f, items[i].label ? items[i].label : "", px, FONT_SEMIBOLD) + 2 * pad + 6;
        if (items[i].count < 0) continue;
        snprintf(n, sizeof(n), "%d", items[i].count);
        w += 10 + font_measure_tnum(f, n, cpx, FONT_MEDIUM);
    }
    return w;
}

void tabbar_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th,
                   int y, tabbar_style_t style,
                   const tabbar_item_t *items, int count, int active,
                   const char *right_meta) {
    if (!r || !f || !th || !items || count <= 0) return;
    int ty = (style == TABBAR_TOP) ? y + 14 : y;   /* TOPBAR_H + 14 = KB_TABS_Y */
    const ui_metrics_t *m = ui_m();   /* console: 54 px tabs, 24 px labels, active = surface_2 */
    int con = m->console, th_h = con ? m->tabs_h : 44, px = con ? m->tab_px : 20, cpx = con ? m->meta_px : 16;
    int pad = con ? 18 : 16;
    int cx = 32, cy = ty + th_h / 2;
    int room = SCREEN_W - 64 - (right_meta && right_meta[0] ? font_measure_tnum(f, right_meta, cpx, FONT_MEDIUM) + 12 : 0);
    int many = count > TABBAR_FIT, all = many ? tabs_w(f, items, count, px, cpx, pad) : 0;
    while (!many && px > 16 && tabs_w(f, items, count, px, cpx, pad) > room) {   /* many tabs or big text: smaller, never cut */
        if (pad > 12) --pad;
        else --px;
    }
    if (many && all > room) {   /* the chosen one stands in the middle, those at the edges are cut: there is more */
        int upto = tabs_w(f, items, active, px, cpx, pad) + 6, to = tabs_w(f, items, active + 1, px, cpx, pad);
        int off = (upto + to) / 2 - room / 2;
        cx -= off < 0 ? 0 : off > all - room ? all - room : off;
    }
    for (int i = 0; i < count; ++i) {
        int on = (i == active);
        int st = on ? FONT_SEMIBOLD : FONT_MEDIUM;
        char lbl[64], cbuf[16];
        kb_sentence(lbl, sizeof(lbl), items[i].label ? items[i].label : "");
        int lw = font_measure(f, lbl, px, st), cw = 0;
        if (items[i].count >= 0) {
            snprintf(cbuf, sizeof(cbuf), "%d", items[i].count);
            cw = 10 + font_measure_tnum(f, cbuf, cpx, FONT_MEDIUM);
        }
        int tw = lw + cw + 2 * pad;
        SDL_Color on_fg = th->text;   /* chosen tab = tonal fill, never the focus plate */
        if (on) draw_rrect(r, cx, ty, tw, th_h, con ? 16 : KB_R_KEY, th->surface_2);
        font_draw(f, r, lbl, cx + pad, kb_ty(cy, px), px, st, on ? on_fg : th->muted);
        if (cw) font_draw_tnum(f, r, cbuf, cx + pad + lw + 10, kb_ty(cy, cpx), cpx, FONT_MEDIUM,
                               on ? on_fg : th->muted);
        cx += tw + 6;
    }
    if (right_meta && right_meta[0])
        font_draw_tnum_right(f, r, right_meta, SCREEN_W - 32, kb_ty(cy, cpx), cpx, FONT_MEDIUM, th->muted);
}
