/* SPDX-License-Identifier: AGPL-3.0-only */
/* Search rendering: flat query field with the live match count, source tabs,
 * grouped result rows with per-source icons (Modern UI 60 px rows; Console UI
 * 84 px rows with an icon tile, the name and its place in words, and a focus
 * fill that glides), the recent-searches landing, and the shared keyboard
 * panel on top while typing (results keep updating behind it). */
#include "domains/search/search_priv.h"
#include "domains/search/search_job.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/osk.h"
#include "core/sprite.h"
#include "core/tabbar.h"
#include "core/types.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MX 32
#define FIELD_Y 84
#define FIELD_H 60
#define LIST_Y 212
#define ROW_H 60

/* Console UI geometry: field 66 px, pill tabs under it, 84 px rows. */
#define C_FIELD_H 66
static int c_field_y(void) { return TOPBAR_H + 10; }
static int c_tabs_y(void) { return c_field_y() + C_FIELD_H + 10; }
static int c_list_y(void) { return c_tabs_y() + ui_m()->tabs_h + 12; }
static int c_row_h(int type) { const ui_metrics_t *m = ui_m(); return type == ROW_HEAD ? 44 : type == ROW_MORE ? m->row_h_sm - 12 : m->row_h_sm; }
#define C_GAP 8

int ss_page_rows(void) {
    if (ui_dots()) return ss_dots_page_rows();
    if (!ui_console()) return RES_PAGE_ROWS;
    return ui_rows_fit(KB_CONTENT_H - 4 - c_list_y(), ui_m()->row_h_sm, C_GAP);
}

static void c_tile(SDL_Renderer *r, const theme_t *th, int x, int cy, int icon, int foc, SDL_Color ink) {
    const ui_metrics_t *m = ui_m();
    int t = m->icon_tile, inv = kb_row_focused(foc);
    draw_rrect(r, x, cy - t / 2, t, t, 16, inv ? th->inv_fg : th->surface_2);
    sprite_icon(r, icon, m->icon_px, x + t / 2, cy, inv ? th->inv_fill : ink);
}

static const char *const k_label[SK_COUNT] = {"Games", "Music", "Videos", "Books", "Photos", "Files", "Settings"};

int ss_kind_icon(int kind) {
    static const int ic[SK_COUNT] = {ICON_GAMES, ICON_MUSIC, ICON_VIDEO, ICON_READER, ICON_PHOTOS, ICON_FILES, ICON_SETTINGS};
    return (kind >= 0 && kind < SK_COUNT) ? ic[kind] : ICON_FILES;
}

static void fmt_count(char *out, size_t cap, int n) {
    if (n >= 1000) snprintf(out, cap, "%d,%03d", n / 1000, n % 1000);
    else snprintf(out, cap, "%d", n);
}

static void render_field(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int c = m->console, fy = c ? c_field_y() : FIELD_Y, fh = c ? C_FIELD_H : FIELD_H, cy = fy + fh / 2;
    int mp = ui_meta_px(), qp = c ? m->primary_px : 24, pp = c ? m->secondary_px : 22;
    draw_rrect(r, MX, fy, SCREEN_W - 2 * MX, fh, c ? 20 : KB_R_KEY, th->surface);
    sprite_icon(r, ICON_SEARCH, c ? 32 : 28, MX + (c ? 38 : 32), cy, th->muted);
    char cnt[48] = "";
    if (sj_indexing()) snprintf(cnt, sizeof(cnt), "Indexing\xE2\x80\xA6");
    else if (ss_query[0] && ss_shown[0]) {
        char n[16];
        fmt_count(n, sizeof(n), ss_total());
        snprintf(cnt, sizeof(cnt), "%s %s", n, ss_total() == 1 ? "match" : "matches");
    }
    if (cnt[0]) font_draw_tnum_right(f, r, cnt, SCREEN_W - MX - (c ? 24 : 20), kb_ty(cy, mp), mp, FONT_MEDIUM, th->muted);
    int tx = MX + (c ? 76 : 64), maxw = SCREEN_W - 2 * MX - (c ? 76 + 200 : 64 + 180);
    if (ss_query[0]) font_draw_ellipsis(f, r, ss_query, tx, kb_ty(cy, qp), maxw, qp, FONT_SEMIBOLD, th->text);
    else font_draw_ellipsis(f, r, "Games, music, videos, books, photos, files, settings", tx, kb_ty(cy, pp), maxw, pp,
                            FONT_REGULAR, th->muted);
}

/* Query empty, keyboard closed: recent searches (or the invitation to type). */
static void render_landing(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int rc = ss_recent_count();
    if (rc == 0) {
        empty_state_t es = {PH_SEARCH, "Search your library", "Games, music, videos, books, photos, files and settings.",
                            "Type", NULL};
        int ey = ui_console() ? c_field_y() + C_FIELD_H + 12 : 164;
        empty_state_render(r, f, th, MX, ey, SCREEN_W - 2 * MX, KB_CONTENT_H - ey - 8, &es);
        return;
    }
    if (ui_console()) {
        const ui_metrics_t *m = ui_m();
        int y0 = c_field_y() + C_FIELD_H + 22, ly = y0 + 34, rh = m->row_h_sm, p = rh + C_GAP, w = SCREEN_W - 2 * MX;
        kb_section_label(r, f, th, MX, y0, w, "Recent searches", NULL);
        static motion_t mo;
        for (int i = 0; i < rc; ++i) if (i != ss_sel || kb_focus_suppressed()) draw_rrect(r, MX, ly + i * p, w, rh, 22, th->surface);
        int ty = ly + ss_sel * p;
        if (abs(ty - (int)mo.to) > p) motion_set(&mo, (float)ty);
        kb_focus_row(r, th, MX, motion_follow(&mo, ty, MO_FOCUS), w, rh);
        for (int i = 0; i < rc; ++i) {
            int cy = ly + i * p + rh / 2, foc = (i == ss_sel), tx = MX + m->row_pad + m->icon_tile + 20;
            c_tile(r, th, MX + m->row_pad, cy, ICON_RECENT, foc, th->text);
            font_draw_ellipsis(f, r, ss_recent_q[i], tx, kb_ty(cy, m->primary_px), MX + w - m->row_pad - tx, m->primary_px,
                               FONT_SEMIBOLD, kb_row_fg(th, foc));
        }
        return;
    }
    kb_section_label(r, f, th, MX, 164, SCREEN_W - 2 * MX, "Recent searches", NULL);
    for (int i = 0; i < rc; ++i) {
        int y = 204 + i * 68;
        if (i == ss_sel) kb_focus_row(r, th, MX, y, SCREEN_W - 2 * MX, 60);
        else draw_rrect(r, MX, y, SCREEN_W - 2 * MX, 60, KB_R_ROW, th->surface);
        sprite_icon(r, ICON_RECENT, 24, MX + 32, y + 30, kb_row_muted(th, i == ss_sel));
        font_draw_ellipsis(f, r, ss_recent_q[i], MX + 64, kb_ty(y + 30, 21), SCREEN_W - 2 * MX - 96, 21,
                           FONT_SEMIBOLD, kb_row_fg(th, i == ss_sel));
    }
}

static void render_row(app_ctx_t *ctx, SDL_Renderer *r, const ss_row_t *row, int y, int focused) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int cy = y + ROW_H / 2, w = SCREEN_W - 2 * MX;
    const si_top_t *t = &ss_top[row->kind];
    char n[16];
    fmt_count(n, sizeof(n), t->total);
    if (row->type == ROW_HEAD) {
        kb_section_label(r, f, th, MX, y + 22, w, k_label[row->kind], n);
        return;
    }
    if (focused) kb_focus_row(r, th, MX, y + 2, w, ROW_H - 4);
    if (row->type == ROW_MORE) {
        char m[64];
        snprintf(m, sizeof(m), "Show all %s %s", n, k_label[row->kind]);
        sprite_icon(r, ICON_LIST, 24, MX + 32, cy, kb_row_muted(th, focused));
        font_draw(f, r, m, MX + 64, kb_ty(cy, 18), 18, FONT_MEDIUM, kb_row_muted(th, focused));
        return;
    }
    const si_hit_t *h = &t->hits[row->idx];
    sprite_icon(r, ss_kind_icon(h->kind), 28, MX + 32, cy, kb_row_fg(th, focused));
    font_draw_ellipsis(f, r, h->name, MX + 64, kb_ty(cy, 21), 520, 21, FONT_SEMIBOLD, kb_row_fg(th, focused));
    font_draw_ellipsis(f, r, h->sub, MX + 604, kb_ty(cy, 18), w - 604 - 20, 18, FONT_REGULAR, kb_row_muted(th, focused));
}

/* Console UI row: section label, 84 px hit row (tile, name, place) or "show all". */
static void c_render_row(app_ctx_t *ctx, SDL_Renderer *r, const ss_row_t *row, int y, int focused) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int rh = c_row_h(row->type), cy = y + rh / 2, w = SCREEN_W - 2 * MX, tx = MX + m->row_pad + m->icon_tile + 20;
    int tw = MX + w - m->row_pad - tx;
    const si_top_t *t = &ss_top[row->kind];
    char n[16];
    fmt_count(n, sizeof(n), t->total);
    if (row->type == ROW_HEAD) { kb_section_label(r, f, th, MX + 8, y + 26, w - 16, k_label[row->kind], n); return; }
    SDL_Color fg = kb_row_fg(th, focused), mu = kb_row_muted(th, focused);
    if (row->type == ROW_MORE) {
        char mtxt[64];
        snprintf(mtxt, sizeof(mtxt), "Show all %s %s", n, k_label[row->kind]);
        sprite_icon(r, ICON_LIST, m->icon_px, MX + m->row_pad + m->icon_tile / 2, cy, mu);
        font_draw_ellipsis(f, r, mtxt, tx, kb_ty(cy, m->secondary_px), tw, m->secondary_px, FONT_MEDIUM, mu);
        return;
    }
    const si_hit_t *h = &t->hits[row->idx];
    c_tile(r, th, MX + m->row_pad, cy, ss_kind_icon(h->kind), focused, th->text);
    int two = h->sub[0] != '\0';
    font_draw_ellipsis(f, r, h->name, tx, kb_ty(two ? cy - rh * 16 / 100 : cy, m->primary_px), tw, m->primary_px, FONT_SEMIBOLD, fg);
    if (two) font_draw_ellipsis(f, r, h->sub, tx, kb_ty(cy + rh * 19 / 100, m->meta_px + 2), tw, m->meta_px + 2, FONT_MEDIUM, mu);
}

static void c_render_list(app_ctx_t *ctx, SDL_Renderer *r, const ss_row_t *rows, int n) {
    const theme_t *th = app_theme(ctx);
    int y = c_list_y(), sel_y = y, sel_h = 0, vis = ss_page_rows();
    int ys[64], laid = 0;
    for (int i = 0; i < vis && ss_scroll + i < n && i < 64; ++i) {
        const ss_row_t *row = &rows[ss_scroll + i];
        ys[i] = y;
        laid = i + 1;
        if (ss_scroll + i == ss_sel) { sel_y = y; sel_h = c_row_h(row->type); }
        else if (row->type != ROW_HEAD) draw_rrect(r, MX, y, SCREEN_W - 2 * MX, c_row_h(row->type), 22, th->surface);
        y += c_row_h(row->type) + C_GAP;
        if (y > KB_CONTENT_H) break;
    }
    static motion_t mo;
    if (abs(sel_y - (int)mo.to) > 2 * (ui_m()->row_h_sm + C_GAP)) motion_set(&mo, (float)sel_y);
    int fy = motion_follow(&mo, sel_y, MO_FOCUS);
    if (sel_h) {
        if (kb_focus_suppressed()) draw_rrect(r, MX, sel_y, SCREEN_W - 2 * MX, sel_h, 22, th->surface);
        else kb_focus_row(r, th, MX, fy, SCREEN_W - 2 * MX, sel_h);
    }
    for (int i = 0; i < laid; ++i) {
        if (ys[i] + c_row_h(rows[ss_scroll + i].type) > KB_CONTENT_H) break;
        c_render_row(ctx, r, &rows[ss_scroll + i], ys[i], ss_scroll + i == ss_sel);
    }
}

static void render_results(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    static ss_row_t rows[SS_MAX_ROWS];
    int n = ss_rows(rows);
    ss_clamp(rows, n);

    static const char *const labels[SS_TABS] = {"All", "Games", "Music", "Videos", "Books", "Photos", "Files", "Settings"};
    tabbar_item_t tabs[SS_TABS];
    for (int i = 0; i < SS_TABS; ++i) tabs[i] = (tabbar_item_t){labels[i], -1};
    char meta[48] = "";
    if (ss_tab > 0) {
        const si_top_t *t = &ss_top[ss_tab_kind(ss_tab)];
        char a[16];
        fmt_count(a, sizeof(a), t->total);
        if (t->total > t->n) snprintf(meta, sizeof(meta), "Best %d of %s", t->n, a);
        else snprintf(meta, sizeof(meta), "%s", a);
    }
    int con = ui_console(), ly = con ? c_list_y() : LIST_Y;
    tabbar_render(r, f, th, con ? c_tabs_y() : 156, TABBAR_PILLS, tabs, SS_TABS, ss_tab, meta[0] ? meta : NULL);

    if (n == 0) {
        char title[64];
        if (ss_tab) snprintf(title, sizeof(title), "No %s match", k_label[ss_tab_kind(ss_tab)]);
        else snprintf(title, sizeof(title), "%s", sj_indexing() ? "Still indexing\xE2\x80\xA6" : "No matches found");
        empty_state_t es = {PH_SEARCH, title, ss_tab ? "Try all, or a shorter search." : "Try a shorter or different search.",
                            "Edit search", NULL};
        empty_state_render(r, f, th, MX, ly, SCREEN_W - 2 * MX, KB_CONTENT_H - ly - 8, &es);
        return;
    }
    if (con) { c_render_list(ctx, r, rows, n); return; }
    for (int i = 0; i < RES_PAGE_ROWS && ss_scroll + i < n; ++i)
        render_row(ctx, r, &rows[ss_scroll + i], LIST_Y + i * ROW_H, ss_scroll + i == ss_sel);
}

void search_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { search_dots_render(ctx, r); return; }
    int over = ss_osk_open || ss_opts_open;
    if (over) kb_focus_suppress(1);
    render_field(ctx, r);
    if (ss_query[0]) render_results(ctx, r);
    else if (!ss_osk_open) render_landing(ctx, r);
    if (over) kb_focus_suppress(0);
    if (ss_osk_open) osk_draw(ctx, r);
    else ss_opts_render(ctx, r);
}
