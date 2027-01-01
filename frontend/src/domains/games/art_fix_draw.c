/* SPDX-License-Identifier: AGPL-3.0-only */
/* Fix sheet and search results drawing (docs/ux/scraper.md §8, §9.2). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/art_fix_priv.h"
#include "domains/games/covers_dots.h"
#include "domains/games/games_cover.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define PX 112
#define PY 96
#define PW 800
#define PH 556

void fix_render_sheet(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { cov_dots_fix(ctx, r); return; }
    if (ui_console()) { fix_render_sheet_big(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    games_cover_begin_frame();
    kb_panel(r, th, PX, PY, PW, PH);
    font_draw(f, r, "Cover and name", PX + 32, kb_ty(PY + 36, 24), 24, FONT_SEMIBOLD, th->text);
    const art_game_t *g = &g_fx.g;
    char file[384], art[352];
    const char *b = strrchr(g->rel, '/');
    snprintf(file, sizeof(file), "%s", b ? b + 1 : g->rel);
    int lx = 144, vx = 244, vw = 400;
    font_draw(f, r, "File", lx, kb_ty(PY + 82, 16), 16, FONT_MEDIUM, th->muted);
    font_draw_wrapped(f, r, file, vx, kb_ty(PY + 82, 18), vw, 18, 26, FONT_REGULAR, th->text);
    font_draw(f, r, "Shown as", lx, kb_ty(PY + 146, 16), 16, FONT_MEDIUM, th->muted);
    font_draw_ellipsis(f, r, g->title, vx, kb_ty(PY + 146, 18), vw, 18, FONT_REGULAR, th->text);
    font_draw(f, r, "Cover", lx, kb_ty(PY + 182, 16), 16, FONT_MEDIUM, th->muted);
    if (g->state == AST_OWN) snprintf(art, sizeof(art), "Your own picture");
    else if (!g->art[0] || g->state == AST_MISS || g->state == AST_NEW) snprintf(art, sizeof(art), "None");
    else snprintf(art, sizeof(art), "%s \xC2\xB7 %s", g->art, art_reason(g->state, g->flags));
    font_draw_ellipsis(f, r, art, vx, kb_ty(PY + 182, 18), vw, 18, FONT_REGULAR, th->text);
    SDL_Texture *t = g->image[0] ? games_cover_get_file(r, g->image) : NULL;
    art_draw_box(ctx, r, 652, PY + 20, 228, 190, t, g->image[0] ? "" : "No cover");

    int ids[R_ROWS], n = fix_rows(ids), pitch = n > 5 ? 54 : 64;
    for (int i = 0; i < n; ++i) {
        int y = PY + 226 + i * pitch, x = 144, w = 736, h = pitch - 6, mid = y + h / 2;
        if (g_fx.sel == i) kb_focus_row(r, th, x, y, w, h);
        else draw_rrect(r, x, y, w, h, KB_R_ROW, th->surface);
        const char *label = fix_row_text(ids[i]);
        int foc = g_fx.sel == i;
        font_draw(f, r, label, x + 20, kb_ty(mid, 20), 20, FONT_SEMIBOLD, kb_row_fg(th, foc));
        if (ids[i] == R_SKIP) kb_toggle(r, th, x + w - 20 - KB_TOGGLE_W, mid - 15, (g->flags & ARF_SKIP) != 0);
        else if (ids[i] == R_SEARCH || ids[i] == R_NAME) {
            font_draw(f, r, "\xE2\x80\xBA", x + w - 28, kb_ty(mid, 22), 22, FONT_MEDIUM, kb_row_muted(th, foc));
            if (ids[i] == R_NAME) {
                int tw = font_measure(f, g->title, 18, FONT_REGULAR), maxw = w - 420 - 44;
                font_draw_ellipsis(f, r, g->title, x + w - 44 - (tw < maxw ? tw : maxw), kb_ty(mid, 18), maxw, 18, FONT_REGULAR, th->muted);
            }
        }
    }
}

void fix_render_results(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { cov_dots_results(ctx, r); return; }
    if (ui_console()) { fix_render_results_big(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    games_cover_begin_frame();
    kb_panel(r, th, PX, PY, PW, PH);
    char t[160];
    const char *head = NULL, *msg = g_fx.rstate == RS_LOADING || g_fx.rstate == RS_LIST ? "Searching\xE2\x80\xA6" : fix_no_result(&head);
    if (g_fx.rstate == RS_EMPTY) snprintf(t, sizeof(t), "Nothing found for \"%s\"", g_fx.query);
    else if (head) snprintf(t, sizeof(t), "%s", head);
    else snprintf(t, sizeof(t), "Results for \"%s\"", g_fx.query);
    font_draw_ellipsis(f, r, t, PX + 28, kb_ty(PY + 40, 24), PW - 56, 24, FONT_SEMIBOLD, th->text);
    if (g_fx.rstate != RS_LIST) {
        char nm[48];
        art_sys_name(g_fx.g.folder, nm, sizeof(nm));
        if (g_fx.rstate == RS_LOADING && !g_fx.g.has_list) { snprintf(t, sizeof(t), "Getting the %s cover list\xE2\x80\xA6", nm); msg = t; }
        font_draw_wrapped(f, r, msg, PX + 28, PY + 84, PW - 56, 18, 26, FONT_REGULAR, th->muted);
        return;
    }
    int lx = 140, ly = 166, lw = 460, vis = 6;
    ui_scroll_follow(&g_fx.rtop, g_fx.rsel, vis, g_fx.ncand);
    int top = g_fx.rtop;
    for (int i = 0; i < vis && top + i < g_fx.ncand; ++i) {
        const cand_t *c = &g_fx.cand[top + i];
        int y = ly + i * 70;
        if (top + i == g_fx.rsel) kb_focus_row(r, th, lx, y, lw, 64);
        else draw_rrect(r, lx, y, lw, 64, KB_R_ROW, th->surface);
        char title[160], sub[128];
        snprintf(title, sizeof(title), "%s", c->name);
        char *paren = strstr(title, " (");
        if (paren) *paren = '\0';
        snprintf(sub, sizeof(sub), "%s%s%s", c->regions[0] ? c->regions : "", c->regions[0] && c->tags[0] ? " \xC2\xB7 " : "", c->tags);
        int foc = top + i == g_fx.rsel;
        font_draw_ellipsis(f, r, title, lx + 18, kb_ty(y + 22, 20), lw - 36, 20, FONT_SEMIBOLD, kb_row_fg(th, foc));
        font_draw_ellipsis(f, r, sub, lx + 18, kb_ty(y + 46, 16), lw - 36, 16, FONT_REGULAR, kb_row_muted(th, foc));
    }
    const cand_t *c = &g_fx.cand[g_fx.rsel];
    SDL_Texture *tex = (g_fx.pv_state == 2 && g_fx.pv_for == g_fx.rsel) ? games_cover_get_file(r, g_fx.pv_path) : NULL;
    const char *note = g_fx.pv_state == 3 && g_fx.pv_for == g_fx.rsel ? g_fx.pv_note : tex ? "" : "Loading\xE2\x80\xA6";
    art_draw_box(ctx, r, 640, ly, 228, 190, tex, note);
    int y = font_draw_wrapped(f, r, c->name, 640, ly + 206, 236, 16, 22, FONT_REGULAR, th->text);
    if (c->same) font_draw(f, r, "Matches your region", 640, y + 6, 16, FONT_REGULAR, th->muted);
    char cnt[64], a[16], b[16];
    art_fmt_count(a, sizeof(a), g_fx.ncand);
    art_fmt_count(b, sizeof(b), g_fx.total);
    if (g_fx.total > g_fx.ncand) snprintf(cnt, sizeof(cnt), "First %s \xC2\xB7 search with more words", a);
    else snprintf(cnt, sizeof(cnt), "%s of %s", a, b);
    font_draw(f, r, cnt, lx, kb_ty(600, 16), 16, FONT_MEDIUM, th->muted);
}
