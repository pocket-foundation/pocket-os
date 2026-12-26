/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Reader menu "contents": the table of contents (EPUB nav / NCX or PDF
 * outline) as its own list, opened from the menu's second row and focused on
 * the chapter being read (like bookmarks). A jumps, B back to the menu. */
#include "domains/ebook/ebook_priv.h"
#include "domains/ebook/ebook_menu_priv.h"
#include "domains/ebook/ebook_doc.h"
#include "domains/ebook/ebook_pages.h"
#include "core/kb.h"

#include <stdio.h>

static int g_sel, g_scroll;

int em_toc_n(void) {
    int n = 0;
    if (pd_is_open()) { pd_toc(&n); return n; }
    const ep_book_t *b = ed_book();
    return b ? b->ntoc : 0;
}

/* Label, target (spine item or page index) and depth of entry i. */
static void toc_get(int i, const char **label, int *target, int *depth) {
    if (pd_is_open()) {
        int n = 0;
        const pf_toc_t *t = pd_toc(&n);
        *label = t[i].label; *target = t[i].page; *depth = t[i].depth;
        return;
    }
    const ep_toc_t *t = &ed_book()->toc[i];
    *label = t->label; *target = t->spine; *depth = t->depth;
}

static int cur_target(void) { return pd_is_open() ? pd_page() : ed_chapter_idx(); }

/* Entry being read: the last one whose target is at or before the position. */
int em_toc_cur(void) {
    int n = em_toc_n(), cur = cur_target(), best = -1, best_t = -1;
    for (int i = 0; i < n; ++i) {
        const char *l; int t, d;
        toc_get(i, &l, &t, &d);
        if (t <= cur && t >= best_t) { best = i; best_t = t; }
    }
    return best;
}

void eb_toc_enter(void) {
    int c = em_toc_cur();
    g_sel = c > 0 ? c : 0;
    g_scroll = 0;
}

void eb_toc_action(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    int n = em_toc_n();
    if (act == ACT_BACK) { em_set_view(MV_MAIN); return; }
    if (act == ACT_SEC) { eb_menu_close(); return; }
    if (n <= 0) return;
    if (act == ACT_UP && g_sel > 0) g_sel--;
    else if (act == ACT_DOWN && g_sel < n - 1) g_sel++;
    else if (act == ACT_L2 || act == ACT_LEFT) { g_sel -= 6; if (g_sel < 0) g_sel = 0; }
    else if (act == ACT_R2 || act == ACT_RIGHT) { g_sel += 6; if (g_sel > n - 1) g_sel = n - 1; }
    else if (act == ACT_CONFIRM) {
        const char *l; int t, d;
        toc_get(g_sel, &l, &t, &d);
        if (pd_is_open()) pd_goto(t); else ed_goto(t);
        eb_menu_close();
    }
}

void eb_toc_render(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int x, w, list_y, vis, pb, n = em_toc_n();
    em_panel(ctx, r, top, bot, "Contents", NULL, &x, &w, &list_y, &vis, &pb);
    if (g_sel >= n) g_sel = n > 0 ? n - 1 : 0;
    em_scroll(g_sel, vis, &g_scroll);
    int rx = x + 16, rw = w - 32, p = em_pitch(), rh = em_row_h(), lp = em_px(0), mp = em_px(2), here_i = em_toc_cur();
    int nv = n - g_scroll < vis ? n - g_scroll : vis;
    em_rows_bg(ctx, r, rx, rw, list_y, nv > 0 ? nv : 0, n > 0 ? g_sel - g_scroll : -1);
    for (int i = g_scroll; i < n && i < g_scroll + vis; ++i) {
        const char *l; int t, d;
        toc_get(i, &l, &t, &d);
        int cy = list_y + (i - g_scroll) * p + rh / 2, foc = (i == g_sel), here = (i == here_i);
        int ind = 28 + d * 28, hw = here ? font_measure(f, "Reading", mp, FONT_MEDIUM) + 28 : 0;
        int rw2 = rw - ind - 28 - (here ? (hw > 90 ? hw : 90) : 0);
        font_draw_ellipsis(f, r, l, rx + ind, kb_ty(cy, lp), rw2, lp, d ? FONT_REGULAR : FONT_MEDIUM, kb_row_fg(th, foc));
        if (here) font_draw_right(f, r, "Reading", rx + rw - 28, kb_ty(cy, mp), mp, FONT_MEDIUM, kb_row_muted(th, foc));
    }
    if (n == 0) {
        int px = em_px(1);
        font_draw(f, r, "This book has no table of contents", x + 44, kb_ty(list_y + (ui_console() ? 36 : 30), px), px,
                  FONT_MEDIUM, th->muted);
    }
    char meta[32] = "";
    if (n > 0) snprintf(meta, sizeof(meta), "%d / %d", g_sel + 1, n);
    em_footer(ctx, r, x, w, pb, n > 0 ? "[A] Go  [B] Back" : "[B] Back", meta);
}
