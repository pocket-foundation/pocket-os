/* SPDX-License-Identifier: AGPL-3.0-only */
/* Console ui fix sheet and search results (same rows and input as
 * art_fix_draw.c / art_fix.c): one large panel, list on the left at reading
 * size, the picture on the right. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/art_fix_priv.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_ui.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define BX 40
#define BW 944
#define BOXX (BX + BW - 32 - 228)

static int panel(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const char *title) {
    const ui_metrics_t *m = ui_m();
    int y = ui_content_top() + 8, h = ui_content_bot() - 8 - y;
    kb_panel(r, th, BX, y, BW, h);
    font_draw_ellipsis(f, r, title, BX + 32, y + 26, BW - 64, m->title_px, FONT_SEMIBOLD, th->text);
    return y;
}

void fix_render_sheet_big(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    games_cover_begin_frame();
    int py = panel(r, f, th, "Cover and name");
    const art_game_t *g = &g_fx.g;
    char file[384], art[352];
    const char *b = strrchr(g->rel, '/');
    snprintf(file, sizeof(file), "%s", b ? b + 1 : g->rel);
    int lx = BX + 32, vx = lx + 80, vw = BOXX - 24 - vx, y = py + 26 + m->title_px + 18, vp = m->secondary_px;
    font_draw(f, r, "File", lx, y + vp - m->meta_px, m->meta_px, FONT_MEDIUM, th->muted);
    font_draw_ellipsis(f, r, file, vx, y, vw, vp, FONT_REGULAR, th->text);
    y += vp + 14;
    if (g->state == AST_OWN) snprintf(art, sizeof(art), "Your own picture");
    else if (!g->art[0] || g->state == AST_MISS || g->state == AST_NEW) snprintf(art, sizeof(art), "None");
    else snprintf(art, sizeof(art), "%s \xC2\xB7 %s", g->art, art_reason(g->state, g->flags));
    font_draw(f, r, "Cover", lx, y + vp - m->meta_px, m->meta_px, FONT_MEDIUM, th->muted);
    font_draw_ellipsis(f, r, art, vx, y, vw, vp, FONT_REGULAR, th->text);
    SDL_Texture *t = g->image[0] ? games_cover_get_file(r, g->image) : NULL;
    art_draw_box(ctx, r, BOXX, py + 26, 228, 190, t, g->image[0] ? "" : "No cover");

    int ids[R_ROWS], n = fix_rows(ids), rh = n > 5 ? 62 : 72, gap = n > 5 ? 6 : 8, w = BOXX - 24 - lx;
    y = py + 26 + m->title_px + 18 + 2 * (vp + 14) + 10;
    for (int i = 0; i < n; ++i, y += rh + gap) {
        int rw = (y < py + 26 + 190 + 12) ? w : BW - 64, foc = g_fx.sel == i;   /* rows below the picture widen */
        const char *label = fix_row_text(ids[i]);
        gui_big_row(r, f, th, lx, y, rw, rh, label, ids[i] == R_NAME ? g->title : NULL, foc);
        if (ids[i] == R_SKIP)
            kb_toggle(r, th, lx + rw - m->row_pad - kb_toggle_w(), y + (rh - kb_toggle_h()) / 2, (g->flags & ARF_SKIP) != 0);
    }
}

void fix_render_results_big(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    games_cover_begin_frame();
    char t[160];
    if (g_fx.rstate == RS_EMPTY) snprintf(t, sizeof(t), "Nothing found for \"%s\"", g_fx.query);
    else snprintf(t, sizeof(t), "Results for \"%s\"", g_fx.query);
    int py = panel(r, f, th, t), lx = BX + 32, ly = py + 26 + m->title_px + 20;
    if (g_fx.rstate != RS_LIST) {
        char nm[48];
        art_sys_name(g_fx.g.folder, nm, sizeof(nm));
        const char *msg = g_fx.rstate == RS_LOADING ? "Searching\xE2\x80\xA6"
                        : g_fx.rstate == RS_EMPTY ? "Try fewer words, or the game's original name."
                        : g_fx.rstate == RS_WAIT ? "The cover list is busy. Try again later"
                        : "Connect to Wi-Fi to search";
        if (g_fx.rstate == RS_LOADING && !g_fx.g.has_list) { snprintf(t, sizeof(t), "Getting the %s cover list\xE2\x80\xA6", nm); msg = t; }
        font_draw_wrapped(f, r, msg, lx, ly, BW - 64, m->secondary_px, m->secondary_px + 10, FONT_REGULAR, th->muted);
        return;
    }
    int rh = m->row_h_sm, gap = 8, lw = BOXX - 24 - lx, bot = ui_content_bot() - 8 - 32 - m->meta_px - 12;
    int vis = ui_rows_fit(bot - ly, rh, gap);
    ui_scroll_follow(&g_fx.rtop, g_fx.rsel, vis, g_fx.ncand);
    int top = g_fx.rtop;
    for (int i = 0; i < vis && top + i < g_fx.ncand; ++i) {
        const cand_t *c = &g_fx.cand[top + i];
        int y = ly + i * (rh + gap), foc = top + i == g_fx.rsel;
        kb_row(r, th, lx, y, lw, rh, foc);
        char title[160], sub[128];
        snprintf(title, sizeof(title), "%s", c->name);
        char *paren = strstr(title, " (");
        if (paren) *paren = '\0';
        snprintf(sub, sizeof(sub), "%s%s%s", c->regions[0] ? c->regions : "", c->regions[0] && c->tags[0] ? " \xC2\xB7 " : "", c->tags);
        font_draw_ellipsis(f, r, title, lx + m->row_pad, y + rh / 2 - 3 - m->secondary_px, lw - 2 * m->row_pad,
                           m->secondary_px, FONT_SEMIBOLD, kb_row_fg(th, foc));
        font_draw_ellipsis(f, r, sub, lx + m->row_pad, y + rh / 2 + 5, lw - 2 * m->row_pad, m->meta_px, FONT_MEDIUM,
                           kb_row_muted(th, foc));
    }
    const cand_t *c = &g_fx.cand[g_fx.rsel];
    SDL_Texture *tex = (g_fx.pv_state == 2 && g_fx.pv_for == g_fx.rsel) ? games_cover_get_file(r, g_fx.pv_path) : NULL;
    const char *note = g_fx.pv_state == 3 && g_fx.pv_for == g_fx.rsel ? g_fx.pv_note : tex ? "" : "Loading\xE2\x80\xA6";
    art_draw_box(ctx, r, BOXX, ly, 228, 190, tex, note);
    int y = font_draw_wrapped(f, r, c->name, BOXX, ly + 206, 228, m->meta_px, m->meta_px + 8, FONT_REGULAR, th->text);
    if (c->same) font_draw(f, r, "Matches your region", BOXX, y + 8, m->meta_px, FONT_REGULAR, th->muted);
    char cnt[64], a[16], b[16];
    art_fmt_count(a, sizeof(a), g_fx.ncand);
    art_fmt_count(b, sizeof(b), g_fx.total);
    if (g_fx.total > g_fx.ncand) snprintf(cnt, sizeof(cnt), "First %s \xC2\xB7 search with more words", a);
    else snprintf(cnt, sizeof(cnt), "%s of %s", a, b);
    font_draw(f, r, cnt, lx, ui_content_bot() - 8 - 28 - m->meta_px, m->meta_px, FONT_MEDIUM, th->muted);
}
