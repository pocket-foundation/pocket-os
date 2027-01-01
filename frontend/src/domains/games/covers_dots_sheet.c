/* SPDX-License-Identifier: AGPL-3.0-only */
/* Covers in the new look: the options, the menu of a system, and one game with its picture ("Cover and name", the search
 * for another one). Input stays in covers_opts.c, covers_sheet.c and art_fix.c. */
#include "domains/games/covers_dots.h"
#include "domains/games/games_cover.h"

#include <stdio.h>
#include <string.h>

/* ---- options ---- */

static int opt_h(int head) { int h = ui_px(head ? 50 : 66); return head ? h : h < 84 ? h : 84; }

void cov_dots_opts(const dk_t *k) {
    static int first;
    const char *l, *v, *h;
    int on, n = 0, sel = g_cv.opt < 1 ? 1 : g_cv.opt;
    while (cov_opt_row(n, &l, &v, &h, &on) >= 0) ++n;
    int want = cov_opt_row(sel - 1, &l, &v, &h, &on) == 0 ? sel - 1 : sel;   /* its heading comes along */
    if (first > want) first = want;
    for (;; ++first) {
        int y = 74;
        for (int i = first; i <= sel; ++i) y += opt_h(cov_opt_row(i, &l, &v, &h, &on) == 0) + 4;
        if (y <= DK_BOT || first >= want) break;
    }
    for (int i = first, y = 74; i < n; ++i) {
        int kind = cov_opt_row(i, &l, &v, &h, &on), foc = i == sel;
        SDL_Rect q = {12, y, 1000, opt_h(!kind)};
        if (y + q.h > DK_BOT) break;
        y += q.h + 4;
        if (!kind) { font_draw(k->f, k->r, l, 30, kb_ty(q.y + q.h - ui_px(19) / 2 - 8, ui_px(19)), ui_px(19), FONT_SEMIBOLD, k->th->muted); continue; }
        dk_row_t w = {.label = l, .sub = foc ? h : NULL, .value = v, .go = kind == 3};
        dk_row(k, q, &w, foc, i == n - 1);
        if (kind == 2) gd_switch(k, on, q.x + q.w - 18, q.y + q.h / 2, foc);
    }
}

/* ---- the menu of a system, a game to fix ---- */

#define PW 500
static const SDL_Rect PIC = {6, 6, PW, 692};
#define RX (6 + PW + 12)
#define RW (SCREEN_W - 6 - RX)

/* The picture large at the left; the words and the keys stand at the right. */
static void picture(const dk_t *k, const char *path, const char *note) {
    SDL_Texture *t = path && path[0] ? games_cover_get_file(k->r, path) : NULL;
    dk_tile(k, PIC);
    if (t) { gd_fit(k, t, NULL, (SDL_Rect){36, 56, PW - 60, 592}, DK_PIC_R, k->th->surface); return; }
    dk_art(k, "frame", PIC.x + PW / 2, 320, 7.6f);
    if (note && note[0]) gd_center(k, note, PIC.x + PW / 2, 470, PW - 60, ui_px(21), FONT_SEMIBOLD, k->th->muted);
}

/* Words in a tile, down to where n rows of rowh begin; returns that y. */
static int words(const dk_t *k, const char *title, const char *sys, const char *text, int n, int rowh) {
    const theme_t *th = k->th;
    int y1 = DK_BOT - 6 - n * (rowh + 4) - 6, x = RX + 24, w = RW - 48;
    dk_tile(k, (SDL_Rect){RX, 6, RW, y1 - 6 - 6});
    int y = 30 + dk_title(k, title, x, 30, w, 42, 26, 3, th->text) + 14;
    if (sys && sys[0] && y < y1 - 60) y += dk_text(k, sys, x, y, w, 19, 1, FONT_MEDIUM, th->muted) + 14;
    if (text && text[0] && y < y1 - 40) dk_text(k, text, x, y, w, 22, (y1 - 20 - y) / ui_px(30), FONT_SEMIBOLD, th->text);
    return y1;
}

void cov_dots_menu(app_ctx_t *ctx, SDL_Renderer *r, const cov_menu_t *m) {
    dk_t k = gd_kit(ctx, r);
    dk_row_t v[6];
    for (int i = 0; i < m->n && i < 6; ++i) {
        int arm = m->armed && i == m->y;
        v[i] = (dk_row_t){.label = arm ? ui_ab("Press A again to delete") : m->lab[i], .value = m->val[i], .danger = arm || !strncmp(m->lab[i], "Delete", 6)};
    }
    if (!m->g) { dk_menu(&k, m->title, v, m->n, m->y); return; }
    char sys[48], t[160];
    int h = ui_px(66);
    gd_page(&k);
    art_sys_name(m->g->folder, sys, sizeof(sys));
    art_clean_title(m->title, t, sizeof(t));
    picture(&k, m->g->state == AST_CHECK ? m->g->image : NULL, NULL);
    int y = words(&k, t[0] ? t : m->title, sys, m->sub, m->n, h);
    for (int i = 0; i < m->n; ++i) dk_row(&k, (SDL_Rect){RX, y + i * (h + 4), RW, h}, &v[i], i == m->y, i == m->n - 1);
}

void cov_dots_fix(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = gd_kit(ctx, r);
    const art_game_t *g = &g_fx.g;
    char sys[48], s[420];
    const char *b = strrchr(g->rel, '/');
    int ids[R_ROWS], n = fix_rows(ids), h = n > 5 ? (ui_px(58) < 70 ? ui_px(58) : 70) : ui_px(62);
    games_cover_begin_frame();
    gd_page(&k);
    art_sys_name(g->folder, sys, sizeof(sys));
    picture(&k, g->image, "No cover");
    if (g->state == AST_OWN) snprintf(s, sizeof(s), "Your own picture");
    else if (!g->art[0] || g->state == AST_MISS || g->state == AST_NEW) snprintf(s, sizeof(s), "No cover found");
    else snprintf(s, sizeof(s), "%s: %.160s", art_reason(g->state, g->flags), g->art);
    size_t at = strlen(s);
    snprintf(s + at, sizeof(s) - at, "\nFile: %.240s", b ? b + 1 : g->rel);
    char *nl = s + at;
    *nl = '\0';
    int y = words(&k, g->title, sys, NULL, n, h), px = ui_px(19), ty = y - 24 - px / 2;
    font_draw_ellipsis(k.f, r, nl + 1, RX + 24, kb_ty(ty, px), RW - 48, px, FONT_MEDIUM, k.th->muted);
    font_draw_ellipsis(k.f, r, s, RX + 24, kb_ty(ty - px - 12, px), RW - 48, px, FONT_SEMIBOLD, k.th->text);
    for (int i = 0; i < n; ++i) {
        SDL_Rect q = {RX, y + i * (h + 4), RW, h};
        dk_row_t w = {.label = fix_row_text(ids[i]), .go = ids[i] == R_SEARCH || ids[i] == R_NAME, .danger = ids[i] == R_REMOVE};
        dk_row(&k, q, &w, i == g_fx.sel, i == n - 1);
        if (ids[i] == R_SKIP) gd_switch(&k, (g->flags & ARF_SKIP) != 0, q.x + q.w - 18, q.y + q.h / 2, i == g_fx.sel);
    }
}

void cov_dots_results(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = gd_kit(ctx, r);
    char s[200], nm[48], title[160], sub[128];
    games_cover_begin_frame();
    gd_page(&k);
    art_sys_name(g_fx.g.folder, nm, sizeof(nm));
    if (g_fx.rstate != RS_LIST) {
        const char *head = "Searching", *why = g_fx.rstate == RS_LOADING ? "" : fix_no_result(&head);
        if (g_fx.rstate == RS_LOADING && !g_fx.g.has_list) snprintf(s, sizeof(s), "Getting the %s cover list\xE2\x80\xA6", nm);
        else if (g_fx.rstate == RS_LOADING) snprintf(s, sizeof(s), "Looking for %s\xE2\x80\xA6", g_fx.query);
        else snprintf(s, sizeof(s), "%s", why);
        dk_empty(&k, (SDL_Rect){6, 6, 1012, 692}, g_fx.rstate == RS_OFFLINE ? "wifi" : "search", head, s);
        return;
    }
    int rh = ui_px(66), step = rh + 4, vis = (DK_BOT - 74) / step;
    dk_head(&k, "Which one", g_fx.query);
    ui_scroll_follow(&g_fx.rtop, g_fx.rsel, vis, g_fx.ncand);
    for (int i = g_fx.rtop; i < g_fx.ncand && i < g_fx.rtop + vis; ++i) {
        const cand_t *c = &g_fx.cand[i];
        snprintf(title, sizeof(title), "%s", c->name);
        char *p = strstr(title, " (");
        if (p) *p = '\0';
        snprintf(sub, sizeof(sub), "%s%s%s", c->regions, c->regions[0] && c->tags[0] ? ", " : "", c->tags);
        dk_row(&k, (SDL_Rect){12, 74 + (i - g_fx.rtop) * step, 622, rh}, &(dk_row_t){.label = title, .sub = sub}, i == g_fx.rsel, i == g_fx.ncand - 1);
    }
    const cand_t *c = &g_fx.cand[g_fx.rsel];
    int mine = g_fx.pv_for == g_fx.rsel;
    char a[16], b[16];
    art_fmt_count(a, sizeof(a), g_fx.ncand);
    art_fmt_count(b, sizeof(b), g_fx.total);
    if (mine && g_fx.pv_state == 3) snprintf(s, sizeof(s), "%s", g_fx.pv_note);
    else if (g_fx.total > g_fx.ncand) snprintf(s, sizeof(s), "%sThe first %s of %s, search with more words", c->same ? "Matches your region. " : "", a, b);
    else snprintf(s, sizeof(s), "%s", c->same ? "Matches your region" : "");
    cd_side(&k, (SDL_Rect){646, 76, 372, 622}, mine && g_fx.pv_state == 2 ? g_fx.pv_path : NULL, !(mine && g_fx.pv_state == 3), c->name, nm, s);
}

void cov_dots_help(app_ctx_t *ctx, SDL_Renderer *r, const char *const *text, int n) {
    dk_t k = gd_kit(ctx, r);
    int y = 100;
    gd_page(&k);
    dk_head(&k, "Matching", NULL);
    dk_tile(&k, (SDL_Rect){6, 78, 1012, 620});
    for (int i = 0; i < n; ++i) y += dk_text(&k, text[i], 34, y, 950, 22, 4, FONT_MEDIUM, i ? k.th->muted : k.th->text) + 22;
}
