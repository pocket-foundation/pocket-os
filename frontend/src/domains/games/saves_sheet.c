/* SPDX-License-Identifier: AGPL-3.0-only */
/* Save states: Y on a game (saves_app.h). The clean-ups say what they free and
 * want a second press; they only ever take quick saves. */
#include "domains/games/saves_priv.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define MAX_ROWS 3
static int  g_open, g_n, g_y, g_armed, g_what[MAX_ROWS];
static char g_lab[MAX_ROWS][48], g_val[MAX_ROWS][32];

static void row(int what, const char *label, const char *val) {
    g_what[g_n] = what;
    snprintf(g_lab[g_n], sizeof(g_lab[0]), "%s", label);
    snprintf(g_val[g_n++], sizeof(g_val[0]), "%s", val);
}

int saves_sheet_open(const save_game_t *g, int inside) {
    long long all = 0, old = 0;
    int q = 0;
    char b[24], t[32];
    for (int i = 0; i < g->n; ++i)
        if (g->f[i].slot >= GST_QUICK) { all += g->f[i].bytes; if (++q > SAVES_KEEP) old += g->f[i].bytes; }
    g_n = g_y = g_armed = 0;
    if (inside && g->rom && g->folder[0]) row(SV_PLAY, "Play from here", "");
    if (q > SAVES_KEEP) {
        saves_bytes(old, b, sizeof(b));
        snprintf(t, sizeof(t), "Frees %s", b);
        row(SV_KEEP10, "Keep the newest 10 quick saves", t);
    }
    if (q) {
        saves_bytes(all, b, sizeof(b));
        snprintf(t, sizeof(t), "Frees %s", b);
        row(SV_ALL, "Delete all quick saves", t);
    }
    return g_open = g_n > 0;
}

void saves_sheet_close(void) { g_open = 0; }
int  saves_sheet_shown(void) { return g_open; }
const char *saves_sheet_hint(void) { return g_armed ? "[A] Delete  [B] Keep" : "[A] Select  [B] Close"; }

int saves_sheet_action(input_action_t act) {
    if (act == ACT_BACK && g_armed) { g_armed = 0; return SV_NONE; }
    if (act == ACT_BACK || act == ACT_SEC) g_open = 0;
    if (act == ACT_UP || act == ACT_DOWN) {
        g_armed = 0;
        if (act == ACT_UP && g_y > 0) --g_y;
        if (act == ACT_DOWN && g_y < g_n - 1) ++g_y;
    }
    if (act != ACT_CONFIRM) return SV_NONE;
    if (g_what[g_y] != SV_PLAY && !g_armed) { g_armed = 1; return SV_NONE; }
    g_open = 0;
    return g_what[g_y];
}

void saves_sheet_render(app_ctx_t *ctx, SDL_Renderer *r, const save_game_t *g) {
    static kb_slide_t slide;
    if (!g_open || !g) return;
    if (ui_dots()) { saves_dots_sheet(ctx, r, g, &(saves_menu_t){g_what, g_lab, g_val, g_n, g_y, g_armed}); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), w = con ? 680 : 600, pad = 20, gy = 8, ch = con ? ui_px(84) : 66;
    int hp = con ? ui_px(28) : 24, sp = con ? ui_px(20) : 17, lp = con ? ui_px(24) : 20, np = con ? ui_px(18) : 16;
    int head = 24 + hp + 10 + sp + 18, foot = np + 32, h = head + g_n * ch + (g_n - 1) * gy + foot;
    int top = ui_content_top(), x = (SCREEN_W - w) / 2, y = top + (ui_content_bot() - top - h) / 2, tw = w - 2 * pad;
    char sub[64], n[24], b[24];
    saves_count(g->n, n, sizeof(n));
    saves_bytes(g->bytes, b, sizeof(b));
    snprintf(sub, sizeof(sub), "%s \xC2\xB7 %s", n, b);
    kb_veil(r, th, 0, 0, SCREEN_W, ui_content_bot());
    draw_rrect_bordered(r, x, y, w, h, con ? 32 : KB_R_PANEL, KB_PANEL_EDGE, th->bg, th->control);
    font_draw_ellipsis(f, r, g->title, x + pad + 8, kb_ty(y + 24 + hp / 2, hp), tw - 16, hp, FONT_BOLD, th->text);
    font_draw(f, r, sub, x + pad + 8, kb_ty(y + 34 + hp + sp / 2, sp), sp, FONT_MEDIUM, th->muted);
    int ry = y + head;
    for (int i = 0; i < g_n; ++i) draw_rrect(r, x + pad, ry + i * (ch + gy), tw, ch, con ? 20 : KB_R_ROW, th->surface);
    if (!g_armed) kb_focus_slide(r, th, &slide, x + pad, ry + g_y * (ch + gy), tw, ch);
    for (int i = 0; i < g_n; ++i) {
        int foc = i == g_y, yy = ry + i * (ch + gy), cy = yy + ch / 2, vw = g_val[i][0] ? font_measure(f, g_val[i], sp, FONT_MEDIUM) : 0;
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        if (foc && g_armed) fg = mu = kb_armed_row(r, th, x + pad, yy, tw, ch, 1);
        font_draw_right(f, r, g_val[i], x + pad + tw - 22, kb_ty(cy, sp), sp, FONT_MEDIUM, mu);
        font_draw_ellipsis(f, r, foc && g_armed ? ui_ab("Press A again to delete") : g_lab[i], x + pad + 22, kb_ty(cy, lp), tw - 60 - vw, lp,
                           FONT_SEMIBOLD, fg);
    }
    font_draw_ellipsis(f, r, "Slots 1 to 5, automatic and before reset always stay", x + pad + 8, kb_ty(y + h - foot / 2, np), tw - 16, np,
                       FONT_MEDIUM, th->muted);
}
