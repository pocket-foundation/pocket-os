/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Reader menu lists: bookmarks (A jump, Y remove) and search results (live
 * while the search worker runs; B cancels). Shared panel chrome too. */
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_menu_priv.h"
#include "domains/ebook/ebook_doc.h"
#include "domains/ebook/ebook_find.h"
#include "domains/ebook/ebook_marks.h"
#include "domains/ebook/ebook_pages.h"
#include "core/ui.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/osk.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <stdlib.h>

static int g_msel, g_mscroll, g_hsel, g_hscroll;

int em_row_h(void) { return ui_console() ? ui_m()->row_h_sm : EM_ROW_H; }
int em_pitch(void) { return ui_console() ? ui_m()->row_h_sm + 8 : EM_ROW_H; }
int em_foot(void) { return ui_console() ? ui_m()->keycap_h + 40 : EM_FOOT; }
int em_px(int role) {
    const ui_metrics_t *m = ui_m();
    if (!m->console) return role == 0 ? 20 : role == 1 ? 18 : 16;
    return role == 0 ? m->primary_px : role == 1 ? m->secondary_px : m->meta_px;
}

void em_rows_bg(app_ctx_t *ctx, SDL_Renderer *r, int rx, int rw, int list_y, int nvis, int sel_i) {
    const theme_t *th = app_theme(ctx);
    int rh = em_row_h(), p = em_pitch();
    if (!ui_console()) {
        if (sel_i >= 0) kb_focus_row(r, th, rx, list_y + sel_i * p, rw, rh);
        return;
    }
    static motion_t mo;
    int focus = sel_i >= 0 && !kb_focus_suppressed();
    for (int i = 0; i < nvis; ++i)
        if (i != sel_i || !focus) draw_rrect(r, rx, list_y + i * p, rw, rh, 22, th->surface);
    if (!focus) return;
    int ty = list_y + sel_i * p;
    if (abs(ty - (int)mo.to) > p) motion_set(&mo, (float)ty);
    kb_focus_row(r, th, rx, motion_follow(&mo, ty, MO_FOCUS), rw, rh);
}

void em_panel(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot, const char *title, const char *sub,
              int *x, int *w, int *list_y, int *vis, int *panel_bot) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int c = m->console, tp = ui_title_px(), sp = c ? m->secondary_px : 16, hd = c ? 84 : 68;
    *x = c ? 56 : 112; *w = c ? SCREEN_W - 112 : 800;
    int y = top + (c ? 24 : 48), h = bot - top - (c ? 48 : 96);
    *vis = (h - hd - em_foot() + (c ? 8 : 0)) / em_pitch();
    if (*vis < 1) *vis = 1;
    if (c) {   /* big rows: the panel is as tall as its rows, so no dead band above the hints */
        int fit = hd + *vis * em_pitch() - 8 + em_foot();
        y += (h - fit) / 2; h = fit;
    }
    if (bot > KB_CONTENT_H) kb_veil(r, th, 0, KB_CONTENT_H, SCREEN_W, bot - KB_CONTENT_H);
    kb_panel(r, th, *x, y, *w, h);
    int ty = y + (c ? 46 : 38);
    font_draw(f, r, title, *x + 28, kb_ty(ty, tp), tp, FONT_SEMIBOLD, th->text);
    int tw = font_measure(f, title, tp, FONT_SEMIBOLD);
    if (sub && sub[0])
        font_draw_ellipsis(f, r, sub, *x + 28 + tw + 24, kb_ty(ty, sp), *w - 80 - tw, sp, FONT_MEDIUM, th->muted);
    *list_y = y + hd;
    *panel_bot = y + h;
}

void em_footer(app_ctx_t *ctx, SDL_Renderer *r, int x, int w, int panel_bot, const char *hints, const char *meta) {
    font_ctx_t *f = app_font(ctx);
    int c = ui_console(), ft = em_foot(), mp = em_px(2);
    int cy = c ? panel_bot - ft / 2 : panel_bot - EM_FOOT + 29;
    shell_draw_hints(ctx, r, x + 28, c ? cy - 15 : panel_bot - EM_FOOT + 14, x + w - (c ? 140 : 120), hints);
    if (meta && meta[0])
        font_draw_tnum_right(f, r, meta, x + w - 28, kb_ty(cy, mp), mp, FONT_MEDIUM, app_theme(ctx)->muted);
}

void em_scroll(int sel, int vis, int *scroll) {
    if (sel < *scroll) *scroll = sel;
    if (sel >= *scroll + vis) *scroll = sel - vis + 1;
    if (*scroll < 0) *scroll = 0;
}

/* Nothing to list: one line (and how to get some) in the middle of the list area. */
static void empty_msg(app_ctx_t *ctx, SDL_Renderer *r, int x, int w, int list_y, int pb, const char *msg, const char *how) {
    font_ctx_t *f = app_font(ctx);
    const theme_t *th = app_theme(ctx);
    int px = em_px(0), hp = em_px(2), cy = (list_y + pb - em_foot()) / 2 - (how ? (hp + 10) / 2 : 0);
    font_draw_ellipsis(f, r, msg, x + (w - font_measure(f, msg, px, FONT_SEMIBOLD)) / 2, kb_ty(cy, px), w - 56, px, FONT_SEMIBOLD, th->text);
    if (how) font_draw_ellipsis(f, r, how, x + (w - font_measure(f, how, hp, FONT_MEDIUM)) / 2, kb_ty(cy + px / 2 + 10 + hp / 2, hp),
                                w - 56, hp, FONT_MEDIUM, th->muted);
}

/* ---- bookmarks ---- */
void eb_marks_enter(void) {
    int ch, pm; uint32_t lo, hi;
    em_cur_pos(&ch, &lo, &hi, &pm);
    g_msel = 0; g_mscroll = 0;
    for (int i = 0; i < bm_count(); ++i)   /* nearest mark at or before the page */
        if (bm_get(i)->ch < ch || (bm_get(i)->ch == ch && bm_get(i)->off < hi)) g_msel = i;
}

void eb_marks_action(app_ctx_t *ctx, input_action_t act) {
    int n = bm_count();
    if (act == ACT_BACK) { em_set_view(MV_MAIN); return; }
    if (act == ACT_SEC) { eb_menu_close(); return; }   /* Y: the reader menu key closes it */
    ui_list_nav(act, &g_msel, n, 6);
    if (n <= 0) return;
    if (act == ACT_CONFIRM) {
        const es_mark_t *m = bm_get(g_msel);
        if (m) em_jump(m->ch, m->off);
        eb_menu_close();
    } else if (act == ACT_CTX) {   /* X: secondary action */
        bm_remove(g_msel);
        if (g_msel >= bm_count() && g_msel > 0) g_msel--;
        shell_toast(ctx, "Bookmark removed", 0);
    }
}

const char *em_chapter_label(int ch) {
    const ep_book_t *b = ed_book();
    const char *t = NULL;
    int best = -1;
    for (int i = 0; b && i < b->ntoc; ++i) {
        if (b->toc[i].spine == ch) return b->toc[i].label;
        if (b->toc[i].spine < ch && b->toc[i].spine > best) { best = b->toc[i].spine; t = b->toc[i].label; }
    }
    return t;
}

void eb_marks_render(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot) {
    if (ui_dots()) { ebd_marks(ctx, r, g_msel); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int x, w, list_y, vis, pb, n = bm_count();
    em_panel(ctx, r, top, bot, "Bookmarks", NULL, &x, &w, &list_y, &vis, &pb);
    em_scroll(g_msel, vis, &g_mscroll);
    int rx = x + 16, rw = w - 32, p = em_pitch(), rh = em_row_h(), lp = em_px(0), vp = em_px(1), mp = em_px(2);
    int nv = n - g_mscroll < vis ? n - g_mscroll : vis, cw = ui_console() ? 220 : 184;
    em_rows_bg(ctx, r, rx, rw, list_y, nv, n > 0 ? g_msel - g_mscroll : -1);
    for (int i = g_mscroll; i < n && i < g_mscroll + vis; ++i) {
        const es_mark_t *m = bm_get(i);
        int ry = list_y + (i - g_mscroll) * p, cy = ry + rh / 2, foc = (i == g_msel);
        char v[24];
        snprintf(v, sizeof(v), "%d%%", m->pm / 10);
        int vw = font_measure_tnum(f, v, vp, FONT_MEDIUM);
        const char *chap = pd_is_open() ? NULL : em_chapter_label(m->ch);
        int lw = rw - 56 - vw - 24 - (chap ? cw + 16 : 0);
        font_draw_ellipsis(f, r, m->label, rx + 28, kb_ty(cy, lp), lw, lp, FONT_MEDIUM, kb_row_fg(th, foc));
        if (chap) font_draw_ellipsis(f, r, chap, rx + rw - 28 - vw - 24 - cw, kb_ty(cy, mp), cw, mp, FONT_MEDIUM, kb_row_muted(th, foc));
        font_draw_tnum_right(f, r, v, rx + rw - 28, kb_ty(cy, vp), vp, FONT_MEDIUM, kb_row_muted(th, foc));
    }
    if (n == 0) empty_msg(ctx, r, x, w, list_y, pb, "No bookmarks yet", "Bookmark a page from this menu, or with X while reading");
    char meta[32] = "";
    if (n > 0) snprintf(meta, sizeof(meta), "%d / %d", g_msel + 1, n);
    em_footer(ctx, r, x, w, pb, n > 0 ? "[A] Go  [X] Remove  [B] Back" : "[B] Back", meta);
}

/* ---- search query (core/osk) ---- */
void eb_query_open(void) {
    static const osk_cfg_t cfg = {"Search in book", "Word or phrase", "Search", 0, SR_QUERY - 1, 2, 0,
                                  "Type at least 2 characters"};
    osk_open_cfg(&cfg, sr_query(), NULL, 0);
}

void eb_query_action(app_ctx_t *ctx, input_action_t act) {
    osk_event_t ev = osk_action(act);
    if (ev == OSK_CANCEL) { osk_reset(); em_set_view(MV_MAIN); return; }
    if (ev != OSK_SUBMIT) return;
    char q[SR_QUERY];
    snprintf(q, sizeof(q), "%s", osk_text());
    osk_reset();
    if (sr_start(ed_book(), q) != 0) { shell_toast(ctx, "Search couldn't start", 1); em_set_view(MV_MAIN); return; }
    ebd_found_note();
    eb_hits_enter();
    em_set_view(MV_HITS);
}

/* The reader is fullscreen, so the keyboard gets its own hint band. */
void eb_query_render(app_ctx_t *ctx, SDL_Renderer *r, int bot) {
    const theme_t *th = app_theme(ctx);
    osk_draw(ctx, r);
    if (bot >= SCREEN_H) {
        draw_rect(r, 0, SCREEN_H - HINTBAR_H, SCREEN_W, HINTBAR_H, th->bg);
        shell_draw_hints(ctx, r, 32, HINTS_Y, SCREEN_W - 32, osk_hint());
    }
}

/* ---- search results ---- */
void eb_hits_enter(void) { g_hsel = 0; g_hscroll = 0; }

void eb_hits_action(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    int n = ui_dots() && !ebd_found_here() ? 0 : sr_count();
    if (act == ACT_BACK) { sr_cancel(); em_set_view(MV_MAIN); return; }
    if (act == ACT_SEC) { sr_cancel(); eb_menu_close(); return; }
    ui_list_nav(act, &g_hsel, n, 6);
    if (ui_dots() && act == ACT_CONFIRM && n == 0 && !sr_running()) { em_set_view(MV_OSK); eb_query_open(); return; }   /* nothing to go to: the keyboard */
    if (act == ACT_CONFIRM && n > 0) {
        const sr_hit_t *h = sr_hit(g_hsel);
        sr_cancel();
        if (h) ed_jump(h->ch, h->off);
        eb_menu_close();
    }
}

void eb_hits_render(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot) {
    if (ui_dots()) { ebd_hits(ctx, r, g_hsel); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int done, total, capped, n = sr_count(), run = sr_running();
    sr_progress(&done, &total, &capped);
    char sub[128];
    if (run) snprintf(sub, sizeof(sub), "\"%s\" \xC2\xB7 searching %d / %d", sr_query(), done, total);
    else snprintf(sub, sizeof(sub), "\"%s\" \xC2\xB7 %d%s result%s", sr_query(), n, capped ? "+" : "", n == 1 ? "" : "s");
    int x, w, list_y, vis, pb;
    em_panel(ctx, r, top, bot, "Search", sub, &x, &w, &list_y, &vis, &pb);
    if (g_hsel >= n) g_hsel = n > 0 ? n - 1 : 0;
    em_scroll(g_hsel, vis, &g_hscroll);
    int rx = x + 16, rw = w - 32, p = em_pitch(), rh = em_row_h(), vp = em_px(1), mp = em_px(2), cw = ui_console() ? 220 : 184;
    int nv = n - g_hscroll < vis ? n - g_hscroll : vis;
    em_rows_bg(ctx, r, rx, rw, list_y, nv > 0 ? nv : 0, n > 0 ? g_hsel - g_hscroll : -1);
    for (int i = g_hscroll; i < n && i < g_hscroll + vis; ++i) {
        const sr_hit_t *h = sr_hit(i);
        if (!h) break;
        int ry = list_y + (i - g_hscroll) * p, cy = ry + rh / 2, foc = (i == g_hsel);
        const char *chap = em_chapter_label(h->ch);
        char cbuf[24];
        if (!chap) { snprintf(cbuf, sizeof(cbuf), "Part %d", h->ch + 1); chap = cbuf; }
        font_draw_ellipsis(f, r, h->snip, rx + 28, kb_ty(cy, vp), rw - 56 - cw - 16, vp, FONT_REGULAR, kb_row_fg(th, foc));
        font_draw_ellipsis(f, r, chap, rx + rw - 28 - cw, kb_ty(cy, mp), cw, mp, FONT_MEDIUM, kb_row_muted(th, foc));
    }
    if (n == 0) empty_msg(ctx, r, x, w, list_y, pb, run ? "Searching\xE2\x80\xA6" : "No matches in this book", NULL);
    char meta[32] = "";
    if (n > 0) snprintf(meta, sizeof(meta), "%d / %d", g_hsel + 1, n);
    em_footer(ctx, r, x, w, pb, run ? (n > 0 ? "[A] Go  [B] Stop" : "[B] Stop") : (n > 0 ? "[A] Go  [B] Back" : "[B] Back"),
              meta);
}
