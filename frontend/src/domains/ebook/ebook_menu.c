/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Reader menu (Y while reading; Y or B closes it): bookmark this page, contents ("chapter 3
 * of 14", opens the table of contents focused on the current chapter;
 * ebook_menu_toc.c; comics have none and no row), bookmarks, music, then per
 * kind search / warm paper / font size (EPUB) or go to page / zoom
 * (comic, PDF).
 * Keybed overlay panel; the page underneath shows no focus.
 * "music player" (user decision 2026-12-13, like the games pause drawer): A
 * opens the full Music app on top, B there comes back to this menu; L1 / X /
 * R1 = prev / play-pause / next from any main row. X also toggles the page
 * bookmark straight from the reading view (eb_toggle_mark). */
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_menu_priv.h"
#include "domains/ebook/ebook_doc.h"
#include "domains/ebook/ebook_find.h"
#include "domains/ebook/ebook_marks.h"
#include "domains/ebook/ebook_pages.h"
#include "domains/ebook/ebook_strip.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/prefs.h"
#include "core/sprite.h"
#include "domains/media/media_session.h"

#include <stdio.h>

typedef enum { MR_MARK, MR_MARKS, MR_SEARCH, MR_PAPER, MR_FONT, MR_GOTO, MR_MUSIC, MR_TOC, MR_ZOOM } mr_t;

static int  g_open, g_view, g_sel, g_scroll, g_goto;
static mr_t g_rows[10];
static int  g_nrows;

int  eb_menu_is_open(void) { return g_open; }
void eb_menu_close(void) { g_open = 0; g_view = MV_MAIN; }
void em_set_view(em_view_t v) { g_view = (int)v; }

static void build(void) {
    g_nrows = 0;
    g_rows[g_nrows++] = MR_MARK;
    if (!(pd_is_open() && pd_kind() == PD_COMIC)) g_rows[g_nrows++] = MR_TOC;   /* comics: go to page */
    g_rows[g_nrows++] = MR_MARKS;
    g_rows[g_nrows++] = MR_MUSIC;
    if (pd_is_open()) {
        g_rows[g_nrows++] = MR_GOTO;
        g_rows[g_nrows++] = MR_ZOOM;
    } else {
        g_rows[g_nrows++] = MR_SEARCH;
        g_rows[g_nrows++] = MR_PAPER;
        g_rows[g_nrows++] = MR_FONT;
    }
}

void em_cur_pos(int *ch, uint32_t *lo, uint32_t *hi, int *pm) {
    if (pd_is_open()) { int off; sv_top(ch, &off); *lo = (uint32_t)off; *hi = *lo + 1; *pm = pd_permille(); return; }
    *ch = ed_chapter_idx();
    ed_page_range(lo, hi);
    *pm = ed_permille();
}

void em_jump(int ch, uint32_t off) {
    if (pd_is_open()) pd_goto_off(ch, (int)off);
    else ed_jump(ch, off);
}

int em_mark_here(void) {
    int ch, pm; uint32_t lo, hi;
    sv_vis_t v;
    for (int i = 0; pd_is_open() && sv_visible(i, &v); ++i) {
        sv_visible_off(&v, &lo, &hi);
        int at = bm_at(v.page, lo, hi);
        if (at >= 0) return at;
    }
    if (pd_is_open()) return -1;
    em_cur_pos(&ch, &lo, &hi, &pm);
    return bm_at(ch, lo, hi);
}

void eb_menu_show(void) {
    build();
    g_open = 1; g_view = MV_MAIN; g_sel = 0; g_scroll = 0;
    g_goto = pd_is_open() ? pd_page() + 1 : 1;   /* focus starts on "bookmark this page" */
}

int eb_page_marked(void) { return em_mark_here() >= 0; }

void eb_toggle_mark(app_ctx_t *ctx) {
    int ch, pm; uint32_t lo, hi;
    em_cur_pos(&ch, &lo, &hi, &pm);
    int at = em_mark_here();
    if (at >= 0) { bm_remove(at); shell_toast(ctx, "Bookmark removed", 0); return; }
    char label[64];
    if (pd_is_open()) snprintf(label, sizeof(label), "Page %d", ch + 1);
    else ed_page_snippet(label, sizeof(label));
    if (bm_add(ch, lo, pm, label[0] ? label : "Bookmark") != 0) shell_toast(ctx, "Bookmarks are full", 1);
    else shell_toast(ctx, "Bookmark added", 0);
}

static int music_loaded(void) { return media_session_status()->title[0] != '\0'; }

/* The full Music app over the open book: Now Playing when a song is loaded, else the library. */
static void open_music(app_ctx_t *ctx) {
    int loaded = music_loaded();
    media_session_set_tab(MEDIA_TAB_MUSIC);
    media_session_set_browse(!loaded);
    media_session_set_from_browse(loaded);
    shell_push(ctx, DOMAIN_MEDIA);
}

/* Back from the Music app: the book full screen again, this menu still open on its row. */
void eb_menu_on_return(app_ctx_t *ctx, domain_id_t from) {
    (void)from;
    if (eb_lvl == EB_LVL_READ && eb_open_idx >= 0 && eb_open_idx < eb_book_cnt)
        shell_set_fullscreen(ctx, eb_readable(&eb_books[eb_open_idx]) && !eb_open_failed);
}

static void main_action(app_ctx_t *ctx, input_action_t act) {
    int n = g_nrows;
    mr_t row = g_rows[g_sel < g_nrows ? g_sel : 0];
    int np = pd_pages();
    if (act == ACT_BACK || act == ACT_SEC) { eb_menu_close(); return; }
    if (act == ACT_L1 || act == ACT_R1 || act == ACT_CTX) {   /* quick music keys from any row */
        if (music_loaded()) {
            if (act == ACT_CTX) media_session_toggle_active();
            else media_session_cmd(act == ACT_R1 ? "NEXT" : "PREV");
        }
        return;
    }
    if (row == MR_GOTO && (act == ACT_LEFT || act == ACT_RIGHT || act == ACT_L2 || act == ACT_R2)) {
        int d = (act == ACT_LEFT) ? -1 : (act == ACT_RIGHT) ? 1 : (act == ACT_L2) ? -10 : 10;
        g_goto += d;
        if (g_goto < 1) g_goto = 1;
        if (g_goto > np) g_goto = np;
        return;
    }
    if (row == MR_FONT && (act == ACT_LEFT || act == ACT_RIGHT)) { eb_step_font(ctx, act == ACT_RIGHT ? 1 : -1, 0); return; }
    if (row == MR_ZOOM && (act == ACT_LEFT || act == ACT_RIGHT)) { eb_strip_zoom(act == ACT_RIGHT ? 1 : -1, 0); return; }
    if (ui_console() && !ui_dots()) {
        if (act == ACT_LEFT  && (g_sel & 1)) g_sel--;
        else if (act == ACT_RIGHT && !(g_sel & 1) && g_sel + 1 < n) g_sel++;
        else if (act == ACT_UP    && g_sel >= 2) g_sel -= 2;
        else if (act == ACT_DOWN  && g_sel + 2 < n) g_sel += 2;
        else if (act == ACT_DOWN  && g_sel + 1 < n) g_sel = n - 1;
        else if (act == ACT_CONFIRM) goto do_confirm;
        return;
    }
    if (act == ACT_UP && g_sel > 0) g_sel--;
    else if (act == ACT_DOWN && g_sel < n - 1) g_sel++;
    else if (act == ACT_L2 || act == ACT_LEFT) { g_sel -= 6; if (g_sel < 0) g_sel = 0; }
    else if (act == ACT_R2 || act == ACT_RIGHT) { g_sel += 6; if (g_sel > n - 1) g_sel = n - 1; }
    else if (act == ACT_CONFIRM) {
    do_confirm:
        switch (row) {
        case MR_MARK:   eb_toggle_mark(ctx); eb_menu_close(); break;
        case MR_MARKS:  g_view = MV_MARKS; eb_marks_enter(); break;
        case MR_TOC:    g_view = MV_TOC; eb_toc_enter(); break;
        case MR_MUSIC:  open_music(ctx); break;
        case MR_SEARCH: g_view = MV_OSK; eb_query_open(); break;
        case MR_PAPER:  eb_toggle_paper(ctx); break;
        case MR_FONT:   eb_cycle_font(ctx); break;
        case MR_GOTO:   pd_goto(g_goto - 1); eb_menu_close(); break;
        case MR_ZOOM:  eb_strip_zoom(1, 1); break;
        }
    }
}

void eb_menu_action(app_ctx_t *ctx, input_action_t act) {
    if (ui_dots() && (g_view == MV_MARKS || g_view == MV_HITS || g_view == MV_TOC) && ebd_list_tab(act)) return;
    if (g_view == MV_MARKS) eb_marks_action(ctx, act);
    else if (g_view == MV_HITS) eb_hits_action(ctx, act);
    else if (g_view == MV_OSK) eb_query_action(ctx, act);
    else if (g_view == MV_TOC) eb_toc_action(ctx, act);
    else main_action(ctx, act);
}

static void value_right(font_ctx_t *f, SDL_Renderer *r, SDL_Color c, int x, int cy, const char *v) {
    int px = em_px(1);
    font_draw_tnum_right(f, r, v, x, kb_ty(cy, px), px, FONT_MEDIUM, c);
}

static int row_icon(mr_t row) {
    static const int ic[] = {ICON_STAR, ICON_LIST, ICON_SEARCH, ICON_SUN, ICON_READER, ICON_READER, ICON_PHONES, ICON_LIST, ICON_ASPECT};
    return ic[row];
}

/* The words of a row; v (cap 48): its value, "" when it has none. */
static const char *row_text(mr_t row, char *v, size_t cap) {
    const char *label = "";
    v[0] = '\0';
    switch (row) {
    case MR_MARK:
        label = em_mark_here() >= 0 ? "Remove bookmark" : "Bookmark this page";
        break;
    case MR_MARKS:  label = "Bookmarks"; snprintf(v, cap, "%d", bm_count()); break;
    case MR_TOC: {
        int n = em_toc_n(), c = em_toc_cur();
        label = "Contents";
        const char *unit = pd_is_open() ? "Section" : "Chapter";
        if (n <= 0) snprintf(v, cap, "None");
        else if (c < 0) snprintf(v, cap, "%d %s%s", n, pd_is_open() ? "section" : "chapter", n == 1 ? "" : "s");
        else snprintf(v, cap, "%s %d of %d", unit, c + 1, n);
        break;
    }
    case MR_SEARCH: label = "Search in book";
        if (sr_query()[0] && sr_count() > 0) snprintf(v, cap, "%d results", sr_count());
        break;
    case MR_PAPER:  label = "Warm paper"; break;
    case MR_FONT:   label = "Font size";
        snprintf(v, cap, "\xE2\x80\xB9 %s \xE2\x80\xBA", eb_size_name(prefs_get()->reader_size)); break;
    case MR_GOTO:   label = "Go to page"; snprintf(v, cap, "\xE2\x80\xB9 %d / %d \xE2\x80\xBA", g_goto, pd_pages()); break;
    case MR_ZOOM:  label = "Zoom"; snprintf(v, cap, "\xE2\x80\xB9 %d%% \xE2\x80\xBA", sv_zoom_pct(sv_zoom())); break;
    case MR_MUSIC: {
        const char *t = media_session_now_title();
        label = music_loaded() && t && t[0] ? t : "Music player";
        if (!music_loaded()) snprintf(v, cap, "Pick a song");
        break;
    }
    }
    return label;
}

static void draw_row(app_ctx_t *ctx, SDL_Renderer *r, mr_t row, int rx, int rw, int cy, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    char v[48];
    const char *label = row_text(row, v, sizeof(v));
    int lx = rx + 28, tg = kb_toggle_w(), lp = em_px(0), right = rx + rw - (m->console ? 20 : 28);
    if (m->console) {   /* icon tile, then the label */
        int t = m->icon_tile, inv = kb_row_focused(foc);
        draw_rrect(r, rx + 12, cy - t / 2, t, t, 16, inv ? th->inv_fg : th->surface_2);
        sprite_icon(r, row_icon(row), m->icon_px, rx + 12 + t / 2, cy, inv ? th->inv_fill : th->text);
        lx = rx + 12 + t + 16;
    }
    int ctl = row == MR_PAPER ? tg + 16 : (row == MR_MUSIC && !v[0]) ? (m->console ? 140 : 108) : 0;
    if (m->console && v[0]) {   /* a cell is half the panel: the value goes under the label, so neither is cut */
        int vp = em_px(2), top = cy - (lp + 6 + vp) / 2;
        font_draw_ellipsis(f, r, label, lx, top, right - lx, lp, FONT_MEDIUM, kb_row_fg(th, foc));
        font_draw_ellipsis(f, r, v, lx, top + lp + 6, right - lx, vp, FONT_MEDIUM, kb_row_muted(th, foc));
        return;
    }
    font_draw_ellipsis(f, r, label, lx, kb_ty(cy, lp), right - (v[0] ? font_measure_tnum(f, v, em_px(1), FONT_MEDIUM) + 12 : ctl) - lx,
                       lp, FONT_MEDIUM, kb_row_fg(th, foc));
    if (row == MR_PAPER) kb_toggle(r, th, right - tg, cy - kb_toggle_h() / 2, eb_warm_paper);
    else if (row == MR_MUSIC && !v[0]) {   /* prev (L1) / play-pause (X) / next (R1) */
        int g = m->console ? 28 : 20, step = m->console ? 48 : 36, gx = right - g / 2;
        SDL_Color mu = kb_row_muted(th, foc), pc = media_session_now_playing() ? kb_row_fg(th, foc) : mu;
        sprite_glyph(r, GLYPH_NEXT, g - 4, gx, cy, mu);
        sprite_glyph(r, media_session_now_playing() ? GLYPH_PAUSE : GLYPH_PLAY, g, gx - step, cy, pc);
        sprite_glyph(r, GLYPH_PREV, g - 4, gx - 2 * step, cy, mu);
    } else if (v[0]) value_right(f, r, kb_row_muted(th, foc), right, cy, v);
}

/* What the keys do on the focused row. */
static const char *main_hints(void) {
    mr_t cur = g_rows[g_sel < g_nrows ? g_sel : 0];
    return cur == MR_GOTO ? "[Left/Right] Page  [L2/R2] \xC2\xB1" "10  [A] Go  [B] Close"
         : cur == MR_FONT || cur == MR_ZOOM ? "[Left/Right] Size  [B] Close"
         : cur == MR_MUSIC && music_loaded() ? "[L1] Prev  [X] Play/Pause  [R1] Next  [A] Open  [B] Close"
         : ui_console() ? "[A] Select  [B] Close" : "[Up/Down] Move  [A] Select  [B] Close";
}

/* Console UI: the rows as a 2-column grid of cells on one overlay panel (theme colours, the kit's hints). */
static void render_grid(app_ctx_t *ctx, SDL_Renderer *r, const char *title) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int n = g_nrows, rows = (n + 1) / 2, pad = 26, gap = 12, hdr_h = 78, ft = em_foot();
    int ch = rows > 4 ? 80 : 88, w = 912, cw = (w - 2 * pad - gap) / 2;
    int h = hdr_h + rows * ch + (rows - 1) * gap + ft, x = (SCREEN_W - w) / 2, py = (SCREEN_H - h) / 2;
    if (py < 24) py = 24;
    kb_veil(r, th, 0, KB_CONTENT_H, SCREEN_W, SCREEN_H - KB_CONTENT_H);
    kb_panel(r, th, x, py, w, h);
    int tp = ui_title_px(), tw = font_measure(f, "Reader", tp, FONT_SEMIBOLD);
    font_draw(f, r, "Reader", x + pad + 2, kb_ty(py + 42, tp), tp, FONT_SEMIBOLD, th->text);
    if (title) font_draw_ellipsis(f, r, title, x + pad + 2 + tw + 24, kb_ty(py + 42, m->secondary_px), w - 2 * pad - tw - 28,
                                  m->secondary_px, FONT_MEDIUM, th->muted);
    static kb_slide_t slide;
    for (int i = 0; i < n; ++i)
        draw_rrect(r, x + pad + (i & 1) * (cw + gap), py + hdr_h + (i / 2) * (ch + gap), cw, ch, 22, th->surface);
    kb_focus_slide(r, th, &slide, x + pad + (g_sel & 1) * (cw + gap), py + hdr_h + (g_sel / 2) * (ch + gap), cw, ch);
    for (int i = 0; i < n; ++i)
        draw_row(ctx, r, g_rows[i], x + pad + (i & 1) * (cw + gap), cw, py + hdr_h + (i / 2) * (ch + gap) + ch / 2, i == g_sel);
    em_footer(ctx, r, x, w, py + h, main_hints(), "");
}

/* The new look: a page with the same rows (ebook_dots_menu.c). */
static void render_dots(app_ctx_t *ctx, SDL_Renderer *r) {
    static const char *const pics[] = {"save", "cards", "find", "half", "text", "book", "note", "list", "full"};
    dk_row_t rows[10];
    char v[10][48];
    for (int i = 0; i < g_nrows; ++i) {
        mr_t m = g_rows[i];
        rows[i] = (dk_row_t){.label = row_text(m, v[i], sizeof(v[i])), .value = v[i], .pic = pics[m]};
        if (m == MR_PAPER) snprintf(v[i], sizeof(v[i]), "%s", eb_warm_paper ? "On" : "Off");
        if (m == MR_MUSIC && music_loaded()) { rows[i].live = media_session_now_playing(); snprintf(v[i], sizeof(v[i]), "%s", rows[i].live ? "Playing" : "Paused"); }
        rows[i].go = m == MR_TOC || m == MR_MARKS || m == MR_SEARCH || m == MR_MUSIC;
    }
    ebd_menu(ctx, r, rows, g_nrows, g_sel, main_hints());
}

void eb_menu_render(app_ctx_t *ctx, SDL_Renderer *r, int top, int bot) {
    if (!g_open) return;
    if (g_view == MV_MARKS) { eb_marks_render(ctx, r, top, bot); return; }
    if (g_view == MV_HITS) { eb_hits_render(ctx, r, top, bot); return; }
    if (g_view == MV_OSK) { eb_query_render(ctx, r, bot); return; }
    if (g_view == MV_TOC) { eb_toc_render(ctx, r, top, bot); return; }
    if (ui_dots()) { render_dots(ctx, r); return; }
    const char *title = (eb_open_idx >= 0 && eb_open_idx < eb_book_cnt) ? eb_books[eb_open_idx].title : NULL;
    if (ui_console()) { render_grid(ctx, r, title); return; }
    int x, w, list_y, vis, pb;
    em_panel(ctx, r, top, bot, "Reader", title, &x, &w, &list_y, &vis, &pb);
    int n = g_nrows;
    em_scroll(g_sel, vis, &g_scroll);
    int rx = x + 16, rw = w - 32, p = em_pitch(), rh = em_row_h();
    em_rows_bg(ctx, r, rx, rw, list_y, n - g_scroll < vis ? n - g_scroll : vis, g_sel - g_scroll);
    for (int row = g_scroll; row < n && row < g_scroll + vis; ++row)
        draw_row(ctx, r, g_rows[row], rx, rw, list_y + (row - g_scroll) * p + rh / 2, row == g_sel);
    char meta[32] = "";
    if (n > vis) snprintf(meta, sizeof(meta), "%d / %d", g_sel + 1, n);
    em_footer(ctx, r, x, w, pb, main_hints(), meta);
}
