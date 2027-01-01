/* SPDX-License-Identifier: AGPL-3.0-only */
/* Emulation settings, save states: the games with their sizes, and one game's saves as pictures
 * (saves_app.h, docs/save-states-mock.html). */
#include "domains/games/saves_priv.h"
#include "core/clock.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"
#include "domains/games/achv_off_tab.h"
#include "domains/games/games_bios_all.h"
#include "domains/games/games_sys_all.h"
#include "domains/games/games_cell.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_ui.h"
#include "domains/games/games_wall.h"

#include <stdio.h>
#include <string.h>

#define LOW_BYTES (512LL << 20)
#define DOT " \xC2\xB7 "

void saves_bytes(long long b, char *out, size_t cap) {
    double m = (double)b / 1048576.0;
    if (m >= 1023.5) snprintf(out, cap, "%.1f GB", m / 1024.0);
    else if (m >= 9.95) snprintf(out, cap, "%.0f MB", m);
    else if (m >= 0.9995) snprintf(out, cap, "%.1f MB", m);
    else snprintf(out, cap, "%lld KB", b > 0 ? (b + 1023) / 1024 : 0);
}

void saves_count(int n, char *out, size_t cap) { snprintf(out, cap, "%d save%s", n, n == 1 ? "" : "s"); }

static const char *system_of(const save_game_t *g) { return g->con >= 0 ? games_wall_label(g->con) : g->folder; }

/* ---- the games ---- */

typedef struct { int x, w, top, bot, h, pitch, cover, in; } rgeo_t;

static rgeo_t geo(void) {
    if (!ui_console()) return (rgeo_t){32, 960, 240, 700, 68, 74, 48, 10};
    int h = ui_px(96);
    rgeo_t g = {378, 614, 152, ui_content_bot(), h, h + 10, 76, 10};
    g.bot = g.top + ui_rows_fit(g.bot - g.top, g.h, 10) * g.pitch - 2;
    return g;
}

int saves_page(void) { if (ui_dots()) return saves_dots_page(); rgeo_t g = geo(); return ui_rows_fit(g.bot - g.top + (g.pitch - g.h), g.h, g.pitch - g.h); }

/* What all of it takes, and what is left on the card. */
static void summary(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const save_set_t *s) {
    char tot[24], num[3][24];
    int low = s->free_bytes >= 0 && s->free_bytes < LOW_BYTES, rows = s->free_bytes >= 0 ? 3 : 2;
    const char *lab[3] = {"Saves", "Games", "Free on the card"};
    saves_bytes(s->bytes, tot, sizeof(tot));
    snprintf(num[0], sizeof(num[0]), "%d", s->saves);
    snprintf(num[1], sizeof(num[1]), "%d", s->n);
    saves_bytes(s->free_bytes, num[2], sizeof(num[2]));
    if (!ui_console()) {
        if (low) lab[2] = "Card almost full";
        draw_rrect(r, 32, 134, 960, 92, 14, th->surface);
        font_draw(f, r, "All save states", 54, kb_ty(158, 16), 16, FONT_MEDIUM, th->muted);
        font_draw_tnum(f, r, tot, 54, kb_ty(194, 32), 32, FONT_BOLD, th->text);
        for (int i = 0; i < rows; ++i) {
            font_draw(f, r, lab[i], 460 + i * 170, kb_ty(158, 16), 16, FONT_MEDIUM, low && i == 2 ? th->text : th->muted);
            font_draw_tnum(f, r, num[i], 460 + i * 170, kb_ty(194, 24), 24, FONT_SEMIBOLD, th->text);
        }
        return;
    }
    const int x = 32, y = 152, w = 330, h = 528, in = 24;
    int lp = ui_px(20), np = ui_px(46), vp = ui_px(24), rh = ui_px(40), foot = y + h - 20 - (low ? 2 * (lp + 8) + 8 : 0);
    draw_rrect(r, x, y, w, h, 28, th->surface);
    font_draw(f, r, "All save states", x + in, kb_ty(y + 22 + lp / 2, lp), lp, FONT_MEDIUM, th->muted);
    font_draw_tnum(f, r, tot, x + in, kb_ty(y + 32 + lp + np / 2, np), np, FONT_BOLD, th->text);
    for (int i = 0; i < rows; ++i) {
        int cy = foot - (rows - i) * rh + rh / 2, vw = font_measure_tnum(f, num[i], vp, FONT_SEMIBOLD);
        font_draw_ellipsis(f, r, lab[i], x + in, kb_ty(cy, lp), w - 2 * in - vw - 10, lp, FONT_MEDIUM, th->muted);
        font_draw_tnum_right(f, r, num[i], x + w - in, kb_ty(cy, vp), vp, FONT_SEMIBOLD, th->text);
    }
    if (low) gui_wrap(r, f, "The card is almost full", x + in, kb_ty(foot + 8 + lp / 2, lp), w - 2 * in, lp, lp + 8, 2, FONT_SEMIBOLD, th->text);
}

static void game_row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const rgeo_t *g, int y, const save_game_t *s, int foc) {
    int con = ui_console(), cy = y + g->h / 2, px = g->x + g->in, rx = g->x + g->w - (con ? 24 : 20);
    const gcell_t box = {g->cover, g->cover, con ? 14 : 8, con ? 4 : 2, 0, 0};
    if (s->rom) games_cell_draw(r, f, th, px, cy - g->cover / 2, &box, s->rom);
    else games_cell_sys(r, f, th, px, cy - g->cover / 2, &box, s->con);
    char val[24], n[24], sub[96];
    saves_bytes(s->bytes, val, sizeof(val));
    saves_count(s->n, n, sizeof(n));
    int vp = con ? ui_px(24) : 20, tp = con ? ui_px(26) : 22, sp = con ? ui_px(20) : 17, tx = px + g->cover + 18;
    int end = rx - font_measure_tnum(f, val, vp, FONT_BOLD) - 20;
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    font_draw_tnum_right(f, r, val, rx, kb_ty(cy, vp), vp, FONT_BOLD, fg);
    if (con) {
        snprintf(sub, sizeof(sub), "%s" DOT "%s", n, s->rom ? system_of(s) : "Not on the card");
        font_draw_ellipsis(f, r, s->title, tx, kb_ty(y + g->h * 33 / 96, tp), end - tx, tp, FONT_SEMIBOLD, s->rom ? fg : mu);
        font_draw_ellipsis(f, r, sub, tx, kb_ty(y + g->h * 67 / 96, sp), end - tx, sp, FONT_MEDIUM, mu);
        return;
    }
    end = rx - 140;   /* one column for the muted words */
    snprintf(sub, sizeof(sub), "%s%s", s->rom ? "" : "Not on the card" DOT, n);
    int sw = font_measure(f, sub, sp, FONT_MEDIUM);
    font_draw(f, r, sub, end - sw, kb_ty(cy, sp), sp, FONT_MEDIUM, mu);
    font_draw_ellipsis(f, r, s->title, tx, kb_ty(cy, tp), end - sw - 20 - tx, tp, FONT_SEMIBOLD, s->rom ? fg : mu);
}

static void games(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const save_set_t *s) {
    static motion_t   scroll;
    static kb_slide_t slide;
    static int        row0, last_sel = -1, last_tab = -1, last_n;
    const saves_view_t *v = saves_view();
    rgeo_t g = geo();
    if (v->by_time != last_tab || s->n != last_n) {
        if (v->by_time != last_tab) row0 = 0;
        scroll.init = 0;
        last_sel = -1; last_tab = v->by_time; last_n = s->n;
    }
    ui_scroll_follow(&row0, v->game, saves_page(), s->n);
    if (gui_slide_hold(&slide, &scroll, &last_sel, v->game, 3)) motion_set(&scroll, (float)(row0 * g.pitch));
    int sc = motion_follow(&scroll, row0 * g.pitch, MO_SCROLL);
    SDL_Rect clip = {g.x - 12, g.top - 8, g.w + 24, g.bot - g.top + 8};
    SDL_RenderSetClipRect(r, &clip);
    for (int pass = 0; pass < 2; ++pass) {   /* the plate slides between the faces and the words */
        for (int i = sc / g.pitch; i < s->n; ++i) {
            int y = g.top + i * g.pitch - sc;
            if (y >= g.bot) break;
            if (pass) game_row(r, f, th, &g, y, &s->v[i], i == v->game && !kb_focus_suppressed());
            else kb_row(r, th, g.x, y, g.w, g.h, 0);
        }
        if (!pass) kb_focus_slide(r, th, &slide, g.x, g.top + v->game * g.pitch - sc, g.w, g.h);
    }
    SDL_RenderSetClipRect(r, NULL);
}

/* ---- one game's saves ---- */

static void kind_of(int slot, char *out, size_t cap) {
    const char *k = slot >= GST_QUICK ? "" : slot == GST_AUTO ? "Automatic" : slot == GST_RESET ? "Before reset"
                  : slot == GST_CHEATS ? "Before cheats" : slot == GST_FRESH ? "Skipped" : NULL;
    if (k) snprintf(out, cap, "%s", k);
    else snprintf(out, cap, "Slot %d", slot);
}

static void save_cell(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const save_game_t *g, int i, SDL_Rect c, int pw, int ph, int foc) {
    int con = ui_console(), armed = foc && saves_view()->armed, wait, px = c.x + (c.w - pw) / 2, py = c.y + 8;
    int ap = con ? ui_px(22) : 19, bp = con ? ui_px(18) : 16;
    const save_file_t *s = &g->f[i];
    char p[900], when[40], sub[64], kind[24], size[24];
    saves_path(g, s->slot, p, sizeof(p));
    SDL_Texture *t = games_thumb(r, p, NULL, &wait);
    if (t) SDL_RenderCopy(r, t, NULL, &(SDL_Rect){px, py, pw, ph});
    else {
        draw_rect(r, px, py, pw, ph, th->display_bg);
        if (!wait) font_draw_center(f, r, "No picture", px + pw / 2, kb_ty(py + ph / 2, bp), bp, FONT_MEDIUM, th->display_muted);
    }
    if (!games_state_time_text(s->at, when, sizeof(when))) snprintf(when, sizeof(when), "Save %d", g->n - i);   /* the clock was not set */
    kind_of(s->slot, kind, sizeof(kind));
    saves_bytes(s->bytes, size, sizeof(size));
    snprintf(sub, sizeof(sub), "%s%s%s", kind, kind[0] ? DOT : "", size);
    int tx = c.x + 14, tw = c.w - 24, ty = py + ph + 8 + ap / 2;
    font_draw_ellipsis(f, r, armed ? "Press X again" : when, tx, kb_ty(ty, ap), tw, ap, FONT_SEMIBOLD, kb_row_fg(th, foc));
    font_draw_ellipsis(f, r, armed ? "To delete this save" : sub, tx, kb_ty(ty + (ap + bp) / 2 + 7, bp), tw, bp, FONT_MEDIUM, kb_row_muted(th, foc));
}

static void saves(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const save_game_t *g) {
    static motion_t scroll;
    static int      row0, last_n = -1;
    static const char *last;
    const int W = 234, X = 32, pw = 218, ph = 164, con = ui_console(), base = con ? 136 : 128;
    int cell = ph + 8 + (con ? ui_px(22) + ui_px(18) : 35) + 30, pitch = cell + 6, sel = saves_view()->save;
    int bot = ui_content_bot() - 4, rows = (g->n + SAVES_COLS - 1) / SAVES_COLS, vis = ui_rows_fit(bot - base, cell, 6);
    char head[64], n[24], b[24];
    saves_count(g->n, n, sizeof(n));
    saves_bytes(g->bytes, b, sizeof(b));
    snprintf(head, sizeof(head), "%s" DOT "%s", n, b);
    int hp = con ? ui_px(24) : 20, sp = con ? ui_px(20) : 17, cy = con ? 106 : 100;
    font_draw_tnum(f, r, head, X, kb_ty(cy, hp), hp, FONT_SEMIBOLD, th->text);
    font_draw_right(f, r, g->rom ? system_of(g) : "Not on the card", 992, kb_ty(cy, sp), sp, FONT_MEDIUM, th->muted);
    if (last != g->stem || last_n != g->n) {   /* another game, or some are gone */
        if (sel < SAVES_COLS) row0 = 0;
        scroll.init = 0; last = g->stem; last_n = g->n;
    }
    ui_scroll_follow(&row0, sel / SAVES_COLS, vis, rows);
    int sc = motion_follow(&scroll, row0 * pitch, MO_SCROLL);
    SDL_Rect clip = {0, base - 4, SCREEN_W, bot + 4 - (base - 4)};
    SDL_RenderSetClipRect(r, &clip);
    games_thumbs_begin();
    for (int i = sc / pitch * SAVES_COLS; i < g->n; ++i) {
        SDL_Rect c = {X + i % SAVES_COLS * (W + 8), base + i / SAVES_COLS * pitch - sc, W, cell};
        if (c.y >= bot) break;
        int foc = i == sel && !kb_focus_suppressed();
        if (foc) kb_focus_cell(r, th, c.x, c.y, c.w, c.h);
        save_cell(r, f, th, g, i, c, pw, ph, foc);
    }
    games_thumbs_end();
    SDL_RenderSetClipRect(r, NULL);
}

void saves_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND); saves_dots_draw(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const save_set_t *s = saves_set();
    const saves_view_t *v = saves_view();
    static const char *const lb[SP_COUNT] = {"Save states", "BIOS files", "Systems", "Achievements"};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    if (!v->inside) gui_tabs(r, f, th, lb, SP_COUNT, v->page);
    if (v->page == SP_BIOS) { games_bios_all_render(r, f, th); return; }
    if (v->page == SP_SYSTEMS) { games_sys_all_render(r, f, th); return; }
    if (v->page == SP_ACHV) { achv_tab_render(ctx, r); return; }
    if (s->n > 0 && !v->inside) {   /* what X changes */
        int px = ui_console() ? ui_px(20) : 16;
        const char *by = v->by_time ? "Last played first" : "Biggest first";
        if (gui_tabs_room(f, by, px)) font_draw_right(f, r, by, 992, kb_ty(ui_console() ? 114 : 102, px), px, FONT_MEDIUM, th->muted);
    }
    if (s->n <= 0) {
        int con = ui_console(), px = con ? ui_px(32) : 26, bp = con ? ui_px(24) : 18, ready = saves_ready();
        font_draw_center(f, r, ready ? "No save states yet" : "Looking at the card\xE2\x80\xA6", SCREEN_W / 2, kb_ty(350, px), px, FONT_SEMIBOLD, th->text);
        if (ready) font_draw_center(f, r, "Hold menu and press Y in a game to make one", SCREEN_W / 2, kb_ty(350 + px / 2 + bp / 2 + 18, bp), bp, FONT_MEDIUM, th->muted);
        return;
    }
    games_cover_begin_frame();
    if (saves_view()->inside && saves_game()) { saves(r, f, th, saves_game()); return; }
    summary(r, f, th, s);
    games(r, f, th, s);
}
