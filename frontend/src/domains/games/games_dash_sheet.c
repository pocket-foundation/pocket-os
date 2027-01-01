/* SPDX-License-Identifier: AGPL-3.0-only */
/* Play Time: Y on a game (games_dash.h). One short column about this game. */
#include "domains/games/games_dash_priv.h"
#include "core/clock.h"
#include "core/dkit.h"
#include "core/kb.h"
#include "core/ui.h"
#include "domains/games/games_time.h"

#include <stdio.h>
#include <string.h>

#define MAX_ROWS 3
static int  g_open, g_n, g_y, g_armed, g_what[MAX_ROWS];
static char g_title[96], g_lab[MAX_ROWS][40], g_sub[MAX_ROWS][64];

static void row(int what, const char *label, const char *sub) {
    g_what[g_n] = what;
    snprintf(g_lab[g_n], sizeof(g_lab[0]), "%s", label);
    snprintf(g_sub[g_n++], sizeof(g_sub[0]), "%s", sub);
}

void games_dash_sheet_open(const game_stat_t *g) {
    char t[32], sub[64] = "";
    snprintf(g_title, sizeof(g_title), "%s", g->title);
    g_open = 1;
    g_n = g_y = g_armed = 0;
    if (!g->rom) { row(DS_FORGET, "Forget this game", "Removes its play time"); return; }
    if (g->done) games_day_text(g->done_when, t, sizeof(t));
    else games_time_text(g->secs, t, sizeof(t));
    if (t[0]) snprintf(sub, sizeof(sub), g->done ? "Finished %s" : "%s played", t);
    row(DS_DONE, g->done ? "Mark as not finished" : "Mark as finished", sub);
    row(DS_FAV, g->rom->favorite ? "Remove from favorites" : "Add to favorites", "");
    if (!clock_valid()) row(DS_CLOCK, "Set the date and time", "Your days need the date");
}

int games_dash_modal(void) { return g_open; }
const char *games_dash_sheet_hint(void) { return g_armed ? "[A] Forget  [B] Keep" : "[A] Select  [B] Close"; }

int games_dash_sheet_action(input_action_t act) {
    if (act == ACT_BACK && g_armed) { g_armed = 0; return DS_NONE; }
    if (act == ACT_BACK || act == ACT_SEC) g_open = 0;
    else if (act == ACT_UP && g_y > 0) --g_y;
    else if (act == ACT_DOWN && g_y < g_n - 1) ++g_y;
    if (act != ACT_CONFIRM) return DS_NONE;
    if (g_what[g_y] == DS_FORGET && !g_armed) { g_armed = 1; return DS_NONE; }
    g_open = 0;
    return g_what[g_y];
}

void games_dash_sheet_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!g_open) return;
    static kb_slide_t slide;
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    if (ui_dots()) {
        dk_row_t v[MAX_ROWS];
        for (int i = 0; i < g_n; ++i) v[i] = (dk_row_t){.label = g_armed ? ui_ab("Press A again to forget") : g_lab[i], .sub = g_armed ? NULL : g_sub[i], .danger = g_what[i] == DS_FORGET};
        dk_menu(&(dk_t){r, f, th}, g_title, v, g_n, g_y);
        return;
    }
    int con = ui_console(), w = con ? 560 : 448, pad = 24, gy = con ? 12 : 8, ch = con ? ui_px(84) : 60;
    int hp = con ? ui_px(24) : 20, sp = con ? ui_px(20) : 16, lp = con ? ui_px(24) : 18, head = 20 + hp + 8 + sp + 16;
    int top = ui_content_top(), h = head + g_n * ch + (g_n - 1) * gy + pad, x = (SCREEN_W - w) / 2, y = top + (ui_content_bot() - top - h) / 2;
    kb_veil(r, th, 0, 0, SCREEN_W, ui_content_bot());
    draw_rrect_bordered(r, x, y, w, h, con ? 32 : KB_R_PANEL, KB_PANEL_EDGE, th->bg, th->control);
    font_draw(f, r, "This game", x + pad + 4, kb_ty(y + 20 + hp / 2, hp), hp, FONT_BOLD, th->text);
    font_draw_ellipsis(f, r, g_title, x + pad + 4, kb_ty(y + 28 + hp + sp / 2, sp), w - 2 * pad - 8, sp, FONT_MEDIUM, th->muted);
    int ry = y + head, tw = w - 2 * pad;
    for (int i = 0; i < g_n; ++i) draw_rrect(r, x + pad, ry + i * (ch + gy), tw, ch, con ? 20 : KB_R_ROW, th->surface);
    if (g_armed) {
        SDL_Color c = kb_armed_row(r, th, x + pad, ry, tw, ch, 1);
        font_draw_center(f, r, ui_ab("Press A again"), x + w / 2, kb_ty(ry + ch / 2, lp), lp, FONT_SEMIBOLD, c);
        return;
    }
    kb_focus_slide(r, th, &slide, x + pad, ry + g_y * (ch + gy), tw, ch);
    for (int i = 0; i < g_n; ++i) {
        int foc = i == g_y, cy = ry + i * (ch + gy) + ch / 2, two = g_sub[i][0] != 0;
        font_draw_ellipsis(f, r, g_lab[i], x + pad + 20, kb_ty(cy - two * (sp + 8) / 2, lp), tw - 40, lp, FONT_SEMIBOLD, kb_row_fg(th, foc));
        if (two) font_draw_ellipsis(f, r, g_sub[i], x + pad + 20, kb_ty(cy + (lp + 6) / 2, sp), tw - 40, sp, FONT_MEDIUM, kb_row_muted(th, foc));
    }
}
