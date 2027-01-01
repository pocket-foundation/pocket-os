/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings lists, both interfaces: one line per setting under short headings,
 * and what the focused one means in the lines below. Used by a category, by
 * "what you changed" and by find. Rows are drawn by settings_view_con.c, the
 * categories by settings_view_grid.c. */
#include "domains/settings/settings_priv.h"
#include "domains/settings/settings_dots.h"
#include "core/dots.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/ui.h"

#include <stdio.h>

int settings_row_px(void)   { return ui_dots() ? ui_px(54) : ui_console() ? ui_px(68) : 60; }
int settings_label_px(void) { return ui_dots() ? ui_px(23) : ui_console() ? ui_m()->primary_px : 22; }
int settings_value_px(void) { return ui_dots() ? ui_px(19) : ui_console() ? ui_m()->secondary_px : 20; }
int settings_help_px(void)  { return ui_dots() ? ui_px(20) : ui_console() ? ui_px(22) : 18; }
int settings_help_lines(void) { return ui_px(100) >= 130 ? 3 : 2; }   /* extra large: the same words need one more */

static int gap_px(void)     { return ui_console() ? 8 : 0; }
static int head_h(void)     { return ui_console() ? ui_px(36) : 34; }
static int head_px(void)    { return ui_dots() ? ui_px(18) : ui_console() ? ui_px(20) : 18; }
static int help_line(void)  { return settings_help_px() * 4 / 3 + (ui_console() ? 0 : 2); }

/* Height of line i with its heading; the first one shown always starts with its own. */
static int line_h(const set_line_t *l) { return (l->head ? head_h() : 0) + settings_row_px() + gap_px(); }

/* Last line that fits whole when `first` is on top. */
static int last_fit(const set_line_t *l, int n, int first, int room) {
    int y = 0, i = first;
    for (; i < n; ++i) {
        y += line_h(&l[i]);
        if (y - gap_px() > room) break;
    }
    return i > first ? i - 1 : first;
}

static void track(SDL_Renderer *r, const theme_t *th, int top, int h, int above, int seen, int all) {
    int bar = h * seen / all, y = top + h * above / all;
    draw_rrect(r, SCREEN_W - 16, top, 6, h, 3, th->track);
    draw_rrect(r, SCREEN_W - 16, y, 6, bar, 3, th->muted);
}

static void help(app_ctx_t *ctx, SDL_Renderer *r, const setting_item_t *it, int x, int y, int w) {
    char text[256], fac[48];
    const char *h = set_help(it);
    snprintf(text, sizeof(text), "%s", h ? h : "");
    if (set_changed(it)) {   /* first, so that it is never the part that is cut */
        set_factory_word(it, fac, sizeof(fac));
        if (fac[0]) snprintf(text, sizeof(text), "Factory: %s. %s", fac, h ? h : "");
    }
    int px = settings_help_px();
    kb_wrap(r, app_font(ctx), text, x, y + (help_line() - px) / 2, w, px, help_line(), settings_help_lines(), FONT_MEDIUM, app_theme(ctx)->muted);
}

void settings_list_draw(app_ctx_t *ctx, SDL_Renderer *r, set_list_t *ls, const void *key, const set_line_t *lines, int n,
                        int sel, int x, int w, int focused) {
    if (n <= 0) return;
    const theme_t *th = app_theme(ctx);
    int con = ui_console(), rh = settings_row_px(), dots = ui_dots(), pad = dots ? 18 : con ? 24 : 20;
    int top = dots ? 82 : con ? ui_content_top() + 12 : 84, bot = ui_content_bot() - (con ? 4 : 2);
    int room = bot - top - settings_help_lines() * help_line() - 10;
    if (ls->key != key || ls->n != n) { ls->first = 0; ls->scroll.init = ls->focus.init = 0; ls->key = key; ls->n = n; }
    if (sel < ls->first) ls->first = sel;
    while (last_fit(lines, n, ls->first, room) < sel) ++ls->first;
    while (ls->first > 0 && last_fit(lines, n, ls->first - 1, room) == n - 1) --ls->first;   /* no empty end */
    int last = last_fit(lines, n, ls->first, room);

    int above = 0, seen = 0, all = 0, sel_y = 0;
    for (int i = 0; i < n; ++i) {
        if (i == sel) sel_y = all + (lines[i].head ? head_h() : 0);
        if (i < ls->first) above += line_h(&lines[i]);
        else if (i <= last) seen += line_h(&lines[i]);
        all += line_h(&lines[i]);
    }
    seen -= gap_px();
    int scroll = above, fy = sel_y;
    if (con) { scroll = motion_follow(&ls->scroll, above, MO_SCROLL); fy = dots ? sel_y : motion_follow(&ls->focus, sel_y, MO_FOCUS); }
    int arrived = !con || dots || (!motion_running(&ls->scroll) && !motion_running(&ls->focus));
    /* the focus spring swings a little past its row: 6 px of air above and below the list */
    SDL_Rect clip = {0, top - 6, SCREEN_W, seen + 12};
    SDL_RenderSetClipRect(r, &clip);
    for (int pass = 0; pass < 2; ++pass) {   /* plates, the focus plate, then what is on them */
        for (int i = 0, y = top - scroll; i < n; y += line_h(&lines[i]), ++i) {
            int ry = y + (lines[i].head ? head_h() : 0);
            if (ry + rh <= top - 6 || y >= top + seen + 6) continue;
            if (pass == 0) {
                if (dots && i < n - 1 && !lines[i + 1].head) dots_line(r, x + pad, ry + rh + gap_px() / 2, w - 2 * pad, th->track);
                else if (con && !dots) kb_row(r, th, x, ry, w, rh, 0);
                continue;
            }
            if (lines[i].head)
                font_draw_ellipsis(app_font(ctx), r, lines[i].head, x + (dots ? pad : con ? 6 : pad), kb_ty(ry - head_h() / 2, head_px()),
                                   w - 2 * pad, head_px(), FONT_SEMIBOLD, th->muted);
            set_line_draw(ctx, r, &lines[i], x, ry, w, rh, focused && i == sel && arrived);
        }
        if (pass == 0 && focused) kb_focus_row(r, th, x, top - scroll + fy, w, rh);
    }
    SDL_RenderSetClipRect(r, NULL);
    if (all - gap_px() > room && !dots) track(r, th, top, seen, above, seen, all - gap_px());
    if (focused) help(ctx, r, lines[sel].it, x + (dots ? pad : con ? 6 : pad), top + (dots || all - gap_px() > room ? room : seen) + 8, w - 2 * (dots ? pad : con ? 6 : pad));
}

/* A category; home = the focus is on the categories. */
void settings_view_render(app_ctx_t *ctx, SDL_Renderer *r, int cat, int row, int home) {
    static set_list_t list;
    int con = ui_console(), n = set_cat_rows(cat);
    if (ui_dots()) {
        if (home) { settings_dots_grid(ctx, r, cat); return; }
        settings_dots_head(ctx, r, g_cat_names[cat], row + 1, n);
    }
    if (con && home) { settings_grid_render(ctx, r, cat); return; }
    set_line_t lines[16];
    if (n > 16) n = 16;
    for (int i = 0; i < n; ++i) {
        const setting_item_t *it = set_cat_item(cat, i);
        lines[i] = (set_line_t){it, it->head, NULL};
    }
    if (!con) settings_rail_render(ctx, r, cat, home);
    settings_list_draw(ctx, r, &list, g_cat_names[cat], lines, n, row, ui_dots() ? 12 : con ? 32 : 336, ui_dots() ? 1000 : con ? 960 : 656, !home);
}
