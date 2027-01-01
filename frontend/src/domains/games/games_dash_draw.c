/* SPDX-License-Identifier: AGPL-3.0-only */
/* Play Time: the summary with its seven days, and the rows (games_dash.h).
 * Console: summary at the left, rows at the right, as the walls have their
 * details panel; modern: a strip above the rows, in the pane beside the rail. */
#include "domains/games/games_dash_priv.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/recents.h"
#include "core/ui.h"
#include "domains/games/achv_list.h"
#include "domains/games/achv_pic.h"
#include "domains/games/games_cell.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_days.h"
#include "domains/games/games_time.h"
#include "domains/games/games_ui.h"
#include "domains/games/games_wall_con.h"
#include "domains/games/games_wall_mod.h"

#include <stdio.h>
#include <string.h>

#define DAYS STATS_WEEK

static void time_words(long long secs, char *out, size_t cap) {
    games_time_text(secs, out, cap);
    if (!out[0]) snprintf(out, cap, "0 min");
}

static SDL_Color mix(SDL_Color a, SDL_Color b, int pct) {   /* pct of a over b, opaque */
    SDL_Color c = {(Uint8)((a.r * pct + b.r * (100 - pct)) / 100), (Uint8)((a.g * pct + b.g * (100 - pct)) / 100),
                   (Uint8)((a.b * pct + b.b * (100 - pct)) / 100), 255};
    return c;
}

/* ---- the seven days ---- */

typedef struct { int x, base, h, cw, gap, rad, px, ly; SDL_Color bar, stub; } chart_t;   /* base = the bars' foot, ly = centre of the letters */

static void chart(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const dash_t *d, const chart_t *c) {
    static const char *const name[7] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
    long long top = 1;
    int today = games_days_today();
    for (int i = 0; i < DAYS; ++i) if (d->day[i] > top) top = d->day[i];
    for (int i = 0; i < DAYS; ++i) {
        int x = c->x + i * (c->cw + c->gap), cx = x + c->cw / 2, now = i == DAYS - 1;
        int h = (int)(d->day[i] * c->h / top);
        if (i < DAYS - d->sums.span) draw_disc(r, cx, c->base - 4, 8, c->stub);   /* not counted yet: never a zero */
        else if (d->day[i] <= 0) draw_rrect(r, x, c->base - 8, c->cw, 8, 4, c->stub);
        else {
            if (h < 8) h = 8;
            draw_rrect(r, x, c->base - h, c->cw, h, h < 2 * c->rad ? h / 2 : c->rad, now ? th->text : c->bar);
        }
        font_draw_center(f, r, name[(today - (DAYS - 1) + i + 4) % 7], cx, kb_ty(c->ly, c->px), c->px,
                         now ? FONT_BOLD : FONT_MEDIUM, now ? th->text : th->muted);
    }
}

/* What the summary says: its big number, and which rows stand under it. */
typedef struct { const char *label, *note; char big[32], today[32], total[32]; int two; } words_t;

static words_t words(const dash_t *d) {
    words_t w = {games_span_label(&d->sums), NULL, "", "", "", 0};
    time_words(d->sums.total, w.total, sizeof(w.total));
    time_words(d->sums.today, w.today, sizeof(w.today));
    if (!w.label) {
        w.label = "Total";
        w.note = d->sums.clock ? "Your days are counted from today" : "Set the date to see your days";
        snprintf(w.big, sizeof(w.big), "%s", w.total);
    } else time_words(d->sums.span == 1 ? d->sums.today : d->sums.week, w.big, sizeof(w.big));
    w.two = d->sums.span > 1;
    return w;
}

static void con_summary(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const dash_t *d) {
    const int x = 32, y = GW_TOP, w = 352, h = 524, in = 24;
    int lp = ui_px(20), np = ui_px(44), vp = ui_px(24), rh = ui_px(44);
    words_t t = words(d);
    draw_rrect(r, x, y, w, h, 28, th->surface);
    font_draw(f, r, t.label, x + in, kb_ty(y + 22 + lp / 2, lp), lp, FONT_MEDIUM, th->muted);
    int cy = y + 22 + lp + 10 + np / 2;
    while (np > 30 && font_measure_tnum(f, t.big, np, FONT_BOLD) > w - 2 * in) --np;
    font_draw_tnum(f, r, t.big, x + in, kb_ty(cy, np), np, FONT_BOLD, th->text);
    cy += ui_px(44) / 2 + 20;
    if (t.note) {
        gui_wrap(r, f, t.note, x + in, kb_ty(cy + lp / 2, lp), w - 2 * in, lp, lp + 8, 3, FONT_MEDIUM, th->muted);
        return;
    }
    int foot = y + h - 20;
    const char *const row[2][2] = {{"Today", t.today}, {"Total", t.total}};
    for (int i = t.two ? 0 : 1; i < 2; ++i) {
        int ry = foot - (2 - i) * rh + rh / 2;
        font_draw(f, r, row[i][0], x + in, kb_ty(ry, lp), lp, FONT_MEDIUM, th->muted);
        font_draw_tnum_right(f, r, row[i][1], x + w - in, kb_ty(ry, vp), vp, FONT_SEMIBOLD, th->text);
    }
    int letters = foot - (t.two ? 2 : 1) * rh - 16 - lp / 2, base = letters - lp / 2 - 10, room = base - cy;
    const chart_t c = {x + in, base, room > 260 ? 260 : room, 34, 11, 10, lp, letters, mix(th->muted, th->surface, 62), th->control};
    chart(r, f, th, d, &c);
}

#define MS_Y 136
#define MS_H 172

static void mod_summary(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const dash_t *d) {
    words_t t = words(d);
    int x = GM_X + 24, ly = MS_Y + 134;
    draw_rrect(r, GM_X, MS_Y, GM_W, MS_H, 14, th->surface);
    font_draw(f, r, t.label, x, kb_ty(MS_Y + 30, 16), 16, FONT_MEDIUM, th->muted);
    font_draw_tnum(f, r, t.big, x, kb_ty(MS_Y + 64, 30), 30, FONT_BOLD, th->text);
    if (t.note) { font_draw(f, r, t.note, x, kb_ty(ly, 18), 18, FONT_MEDIUM, th->muted); return; }
    const char *const row[2][2] = {{"Today", t.today}, {"Total", t.total}};
    for (int i = t.two ? 0 : 1; i < 2; ++i) {
        x += font_draw(f, r, row[i][0], x, kb_ty(ly, 16), 16, FONT_MEDIUM, th->muted) + 10;
        x += font_draw_tnum(f, r, row[i][1], x, kb_ty(ly, 18), 18, FONT_SEMIBOLD, th->text) + 28;
    }
    const chart_t c = {GM_X + GM_W - 20 - 298, MS_Y + MS_H - 40, 104, 34, 10, 8, 16, MS_Y + MS_H - 20, th->control, th->track};
    chart(r, f, th, d, &c);
}

/* ---- the lists ---- */

typedef struct { int x, w, top, bot, h, pitch, cover, in; } rgeo_t;

static rgeo_t geo(void) {
    if (!ui_console()) return (rgeo_t){GM_X, GM_W, 320, 698, 56, 58, 40, 8};
    int h = ui_px(96);
    rgeo_t g = {GW_X, GW_W, GW_TOP, ui_content_bot(), h, h + 8, 72, 12};
    g.bot = g.top + ui_rows_fit(g.bot - g.top, g.h, 8) * g.pitch - 2;   /* whole rows, no slice of the next */
    return g;
}

int games_dash_page(void) { if (ui_dots()) return games_dash_dots_page(); rgeo_t g = geo(); return ui_rows_fit(g.bot - g.top + (g.pitch - g.h), g.h, g.pitch - g.h); }

static void row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const rgeo_t *g, int y, const game_stat_t *s, int list, int foc) {
    int con = ui_console(), sys = games_stat_con(s), cy = y + g->h / 2, px = g->x + g->in, py = cy - g->cover / 2;
    const gcell_t box = {g->cover, g->cover, con ? 14 : 8, con ? 4 : 2, 0, 0};
    if (s->rom) games_cell_draw(r, f, th, px, py, &box, s->rom);
    else games_cell_sys(r, f, th, px, py, &box, sys);
    if (s->done) { int d = con ? 26 : 18; games_mark_done(r, th, px + g->cover + 4 - d, py + g->cover + 4 - d, d); }

    char val[32] = "", tm[32], sub[128], tag[24] = "";
    games_time_text(s->secs, tm, sizeof(tm));
    if (list == STATS_MOST) snprintf(val, sizeof(val), "%s", tm);
    else games_day_text(list == STATS_LAST ? s->last : s->done_when, val, sizeof(val));
    if (sys >= 0) kb_upper(tag, sizeof(tag), games_lib_console(sys)->tag);
    const char *where = !s->rom ? "Not on the card" : con ? games_wall_label(sys) : tag;
    snprintf(sub, sizeof(sub), "%s%s%s", list == STATS_MOST ? "" : tm, list != STATS_MOST && tm[0] ? " \xC2\xB7 " : "", where);

    int vp = con ? (ui_px(24) > 28 ? 28 : ui_px(24)) : 20, tp = con ? ui_px(28) : 20, sp = con ? ui_px(20) : 16;
    int tx = px + g->cover + (con ? 18 : 16), rx = g->x + g->w - (con ? 24 : 20);
    int end = rx - (val[0] ? font_measure_tnum(f, val, vp, FONT_BOLD) + 20 : 0);   /* the value is never cut */
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    if (val[0]) font_draw_tnum_right(f, r, val, rx, kb_ty(cy, vp), vp, FONT_BOLD, fg);
    if (con) {
        font_draw_ellipsis(f, r, s->title, tx, kb_ty(y + g->h * 33 / 96, tp), end - tx, tp, FONT_SEMIBOLD, s->rom ? fg : mu);
        font_draw_ellipsis(f, r, sub, tx, kb_ty(y + g->h * 66 / 96, sp), end - tx, sp, FONT_MEDIUM, mu);
        return;
    }
    if (end > g->x + g->w - 170) end = g->x + g->w - 170;   /* one column for the muted words */
    int sw = font_measure(f, sub, sp, FONT_MEDIUM);
    font_draw(f, r, sub, end - sw, kb_ty(cy, sp), sp, FONT_MEDIUM, mu);
    font_draw_ellipsis(f, r, s->title, tx, kb_ty(cy, tp), end - sw - 16 - tx, tp, FONT_SEMIBOLD, s->rom ? fg : mu);
}

static void two_lines(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int cx, int cy, const char *a, const char *b, int max) {
    int con = ui_console(), px = con ? ui_px(32) : 24, bp = con ? ui_px(24) : 18;
    font_draw_center(f, r, a, cx, kb_ty(cy - px / 2 - 6, px), px, FONT_SEMIBOLD, th->text);
    while (bp > 16 && font_measure(f, b, bp, FONT_REGULAR) > max) --bp;
    font_draw_center(f, r, b, cx, kb_ty(cy + bp / 2 + 10, bp), bp, FONT_REGULAR, th->muted);
}

static void rows(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const dash_t *d) {
    static motion_t   scroll;
    static kb_slide_t slide;
    static int        row0, last_sel = -1, last_list = -1, last_n;
    rgeo_t g = geo();
    if (d->n <= 0) {
        int done = d->list == STATS_DONE;
        if (d->list == DASH_ACHV) {
            const char *a, *b;
            games_dash_achv_empty(&a, &b);
            two_lines(r, f, th, g.x + g.w / 2, (g.top + g.bot) / 2, a, b, g.w);
            last_list = -1;
            return;
        }
        two_lines(r, f, th, g.x + g.w / 2, (g.top + g.bot) / 2, done ? "Nothing finished yet" : "No play time yet",
                  done ? "Press Y on a game, then mark as finished." : "Play any game. Its time is counted here automatically.", g.w);
        last_list = -1;
        return;
    }
    if (d->list != last_list || d->n != last_n) {
        if (d->list != last_list) row0 = 0;
        scroll.init = 0;
        last_sel = -1;
        last_list = d->list; last_n = d->n;
    }
    ui_scroll_follow(&row0, d->sel, games_dash_page(), d->n);
    if (gui_slide_hold(&slide, &scroll, &last_sel, d->sel, 3)) motion_set(&scroll, (float)(row0 * g.pitch));
    int sc = motion_follow(&scroll, row0 * g.pitch, MO_SCROLL);
    SDL_Rect keep, clip = {g.x - 12, g.top - 8, g.w + 24, g.bot - g.top + 8};
    int had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &keep);
    SDL_RenderSetClipRect(r, &clip);
    int first = sc / g.pitch;
    for (int pass = 0; pass < 2; ++pass) {   /* the plate slides between the faces and the words */
        for (int i = first; i < d->n; ++i) {
            int y = g.top + i * g.pitch - sc;
            if (y >= g.bot) break;
            if (y + g.h <= g.top - 8) continue;
            int foc = i == d->sel && !kb_focus_suppressed();
            if (pass && d->list == DASH_ACHV) games_dash_achv_row(r, f, th, (SDL_Rect){g.x, y, g.w, g.h}, g.cover, g.in, i, foc);
            else if (pass) row(r, f, th, &g, y, &d->v[i], d->list, foc);
            else kb_row(r, th, g.x, y, g.w, g.h, 0);
        }
        if (!pass) kb_focus_slide(r, th, &slide, g.x, g.top + d->sel * g.pitch - sc, g.w, g.h);
    }
    SDL_RenderSetClipRect(r, had ? &keep : NULL);
}

/* ---- the lists' names ---- */

static int keycap(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, const char *k) {
    int px = ui_px(20), w = font_measure(f, k, px, FONT_BOLD) + 24;
    if (w < 44) w = 44;
    draw_rrect(r, x, GW_CHIPS - 22, w, 44, 22, th->surface_2);
    font_draw_center(f, r, k, x + w / 2, kb_ty(GW_CHIPS, px), px, FONT_BOLD, th->text);
    return w;
}

static void incognito(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int rx, int cy, int room) {
    int con = ui_console(), px = con ? 20 : 16, h = con ? 38 : 32;
    const char *t = "Incognito \xC2\xB7 not counting";
    if (font_measure(f, t, px, FONT_BOLD) + 28 > room) t = "Incognito";
    int w = font_measure(f, t, px, FONT_BOLD) + 28;
    draw_rrect(r, rx - w, cy - h / 2, w, h, con ? 12 : 8, th->play);
    font_draw(f, r, t, rx - w + 14, kb_ty(cy, px), px, FONT_BOLD, th->play_fg);
}

static void tabs(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const dash_t *d) {
    char done[24] = "Finished";
    if (d->sums.finished) snprintf(done, sizeof(done), "Finished %d", d->sums.finished);
    const char *const lb[DASH_LISTS] = {"Most played", "Last played", done, "Achievements"};
    if (!ui_console()) {
        int x = kb_tabs(r, f, th, GM_X, 80, GM_W, lb, DASH_LISTS, d->list, NULL);
        if (recents_paused()) incognito(r, f, th, GM_X + GM_W, 102, GM_X + GM_W - x - 12);
        return;
    }
    int px = ui_px(20), pad = px > 22 ? 24 : 40, x = 32 + keycap(r, f, th, 32, "L1") + 10;   /* large text: closer together */
    for (int i = 0; i < DASH_LISTS; ++i) {
        int cur = i == d->list, w = font_measure(f, lb[i], px, FONT_BOLD) + pad;
        if (cur) draw_rrect(r, x, GW_CHIPS - 24, w, 48, 24, th->surface_2);
        font_draw_center(f, r, lb[i], x + w / 2, kb_ty(GW_CHIPS, px), px, FONT_BOLD, cur ? th->text : th->muted);
        x += w + 4;
    }
    x += 6 + keycap(r, f, th, x + 6, "R1");
    if (recents_paused() && 992 - x - 12 > 130) incognito(r, f, th, 992, GW_CHIPS, 992 - x - 12);
}

void games_dash_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const dash_t *d = games_dash_state();
    if (games_dash_achv_shown()) { achv_list_render(ctx, r, 0); return; }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    achv_pic_begin();
    games_cover_begin_frame();
    if (ui_dots()) { games_dash_dots_render(ctx, r, d); return; }
    if (!games_dash_any()) {
        int con = ui_console();
        two_lines(r, f, th, con ? SCREEN_W / 2 : GM_X + GM_W / 2, 380, "No play time yet", "Play any game. Its time is counted here automatically.", con ? 960 : GM_W);
        if (recents_paused()) incognito(r, f, th, con ? 992 : GM_X + GM_W, con ? GW_CHIPS : 102, 400);
        return;
    }
    tabs(r, f, th, d);
    if (ui_console()) con_summary(r, f, th, d);
    else mod_summary(r, f, th, d);
    rows(r, f, th, d);
}
