/* SPDX-License-Identifier: AGPL-3.0-only */
/* Play Time in the new look: the hours, a year of days as dots (the longer, the larger) and the list under them
 * (games_dash.h). Only what was played: no goals, no streaks, no shares. */
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_dash_priv.h"
#include "domains/games/games_days.h"
#include "domains/games/games_time.h"
#include "domains/games/games_wall.h"
#include "domains/games/achv_list.h"
#include "domains/games/achv_pic.h"
#include "core/recents.h"

#include <stdio.h>

#define TOP 260
static int step(void) { return ui_px(88) < 110 ? ui_px(88) : 110; }
int games_dash_dots_page(void) { return (DK_BOT - TOP) / step(); }

static void time_words(long long s, char *out, size_t cap) { games_time_text(s, out, cap); if (!out[0]) snprintf(out, cap, "0 min"); }

static void hours(const dk_t *k, const dash_t *d) {
    const theme_t *th = k->th;
    char s[24], w[64], t[40];
    long long h = d->sums.total / 3600;
    float p = 7.2f;
    dk_tile(k, (SDL_Rect){6, 70, 276, 180});
    snprintf(s, sizeof(s), "%lld", h ? h : d->sums.total / 60);
    while (p > 4 && dots_text_w(s, p) > 236) p -= 0.4f;
    dots_text(k->r, s, 24, 86, p, th->text, DOTS_LEFT);
    dk_text(k, h ? "hours in all" : "minutes in all", 26, 180, 246, 19, 1, FONT_SEMIBOLD, th->muted);
    if (d->sums.span > 1) {
        time_words(d->sums.week, t, sizeof(t));
        snprintf(w, sizeof(w), d->sums.span >= 7 ? "%s this week" : "%s in %d days", t, d->sums.span);
    } else snprintf(w, sizeof(w), "%s", d->sums.clock ? "Days count from today" : "Set the date for days");
    int px = 19;
    while (px > 16 && font_measure(k->f, w, ui_px(px), FONT_SEMIBOLD) > 246) --px;
    dk_text(k, w, 26, 180 + ui_px(19) + 9, 250, px, 1, FONT_SEMIBOLD, th->muted);
}

/* 53 weeks of seven days, Monday on top, today last. */
static void year(const dk_t *k, const dash_t *d) {
    static const char mon[] = "JFMAMJJASOND";
    const theme_t *th = k->th;
    const float p = 13.2f;
    const int x0 = 306, y0 = 84;
    dk_tile(k, (SDL_Rect){294, 70, 724, 180});
    int today = games_days_today(), wd = (today + 3) % 7, cells = 52 * 7 + wd + 1, first = today - cells + 1, last = -1;
    dots_field(k->r, x0, y0, 53, 7, 0, p, 0.26f, th->track, th->track);
    long long top = 3600;
    if (today > 0) {
        for (int i = 0; i < DASH_YEAR; ++i) if (d->year[i] > top) top = d->year[i];
        if (top > 4 * 3600) top = 4 * 3600;   /* one long day does not make the others small */
        for (int i = 0; i < cells; ++i) {
            long long s = d->year[DASH_YEAR - cells + i];
            int x = x0 + (int)((float)(i / 7) * p + 0.5f), y = y0 + (int)((float)(i % 7) * p + 0.5f);
            int now = i == cells - 1, q = s <= 0 ? 0 : s * 4 >= top * 3 ? 4 : s * 2 >= top ? 3 : s * 4 >= top ? 2 : 1;
            if (q || now) gd_dots(k, x, y, 1, 1, 0, 1, p, now ? 1.0f : 0.3f + 0.16f * (float)q, now ? DOTS_LIVE : th->text);
            int ymd = games_days_ymd(first + i), m = ymd / 100 % 100 - 1;
            if (ymd % 100 == 1 && m != last && i / 7 < 52) {
                char l[2] = {mon[m >= 0 && m < 12 ? m : 0], 0};
                font_draw_center(k->f, k->r, l, x + 7, kb_ty(190, 16), 16, FONT_MONO, th->muted);
                last = m;
            }
        }
    }
    char t[40], s[64] = "";
    int px = ui_px(18), room = 688;
    if (d->sums.clock) { time_words(d->sums.today, t, sizeof(t)); snprintf(s, sizeof(s), "%s today", t); }
    if (s[0]) { gd_right(k, s, 1000, 224, px, FONT_SEMIBOLD, th->text); room -= font_measure(k->f, s, px, FONT_SEMIBOLD) + 20; }
    const char *say = recents_paused() ? "Incognito, not counting" : today > 0 ? "A dot for each day, the longer the larger" : "Set the date to see your days";
    font_draw_ellipsis(k->f, k->r, say, 312, kb_ty(224, px), room, px, FONT_SEMIBOLD, recents_paused() ? th->text : th->muted);
}

static void row(const dk_t *k, const dash_t *d, int i, int y, int w) {
    const game_stat_t *s = &d->v[i];
    int foc = i == d->sel, h = step() - 8, sys = games_stat_con(s), cy = y + h / 2, rx = 12 + w - 18, x = 124;
    SDL_Rect q = {12, y, w, h}, pic = {22, cy - 35, 84, 70};
    gd_ink_t c = gd_ink(k, foc);
    SDL_Color face = kb_row_focused(foc) ? k->th->inv_fill : k->th->bg;
    char val[40] = "", tm[40], sub[128];
    dk_plate(k, q, x, foc, i == d->n - 1);
    if (s->rom) gd_app_cover(k, s->rom, pic, 12, kb_row_focused(foc) ? c.off : k->th->surface_2, face, 0);
    else {
        draw_rrect(k->r, pic.x, pic.y, pic.w, pic.h, 12, kb_row_focused(foc) ? c.off : k->th->surface_2);
        if (sys >= 0) dots_caps(k->r, games_lib_console(sys)->tag, pic.x + 42, cy - 8, 2.4f, c.mut, DOTS_CENTER);
    }
    games_time_text(s->secs, tm, sizeof(tm));
    if (d->list == STATS_MOST) snprintf(val, sizeof(val), "%s", tm);
    else games_day_text(d->list == STATS_LAST ? s->last : s->done_when, val, sizeof(val));
    const char *where = !s->rom ? "Not on the card" : games_wall_label(sys);
    snprintf(sub, sizeof(sub), "%s%s%s", where, d->list != STATS_MOST && tm[0] ? ", " : "", d->list != STATS_MOST ? tm : "");
    int vp = ui_px(21) < 27 ? ui_px(21) : 27, vw = d->list == STATS_MOST ? font_measure(k->f, "88 h 88 min", vp, FONT_MEDIUM) : font_measure(k->f, val, vp, FONT_MEDIUM);
    gd_right(k, val, rx, cy, vp, FONT_MEDIUM, c.mut);
    rx -= vw + 20;
    if (d->list == STATS_MOST) {
        long long top = d->v[0].secs > 0 ? d->v[0].secs : 1;
        int n = (int)((s->secs * 10 + top - 1) / top);
        dots_field(k->r, rx - 170, cy - 9, 10, 1, n < 1 ? 1 : n, 17, 0.72f, c.ink, c.off);
        rx -= 190;
    }
    if (s->done) { dots_pic(k->r, "tick", rx, cy, 2.6f, c.ink, DOTS_RIGHT); rx -= 44; }
    int px = ui_px(23) < 29 ? ui_px(23) : 29, sp = ui_px(18);
    font_draw_ellipsis(k->f, k->r, s->title, x, kb_ty(cy - sp * 6 / 10 - 2, px), rx - x, px, FONT_SEMIBOLD, s->rom ? c.ink : c.mut);
    font_draw_ellipsis(k->f, k->r, sub, x, kb_ty(cy + px * 6 / 10 + 2, sp), rx - x, sp, FONT_MEDIUM, c.mut);
}

static void rail(const dk_t *k, const dash_t *d, int vis) {
    static char num[40][8];
    const char *name[40];
    int n = (d->n + vis - 1) / vis, by = 1;
    while (n / by > 38) ++by;
    int m = 0;
    for (int i = 0; i < n && m < 40; i += by) { snprintf(num[m], sizeof(num[m]), "%d", i * vis + 1); name[m] = num[m]; ++m; }
    int cur = d->sel / vis / by;
    dk_rail(k, name, m, cur < m ? cur : m - 1, TOP, DK_BOT - 8);
}

void games_dash_dots_render(app_ctx_t *ctx, SDL_Renderer *r, const dash_t *d) {
    dk_t k = gd_kit(ctx, r);
    char done[24] = "Finished";
    static int first, list = -1;
    gd_page(&k);
    if (!games_dash_any()) {
        dk_empty(&k, (SDL_Rect){6, 6, 1012, 692}, "clock", "No play time yet",
                 recents_paused() ? "Incognito is on: what you play now is not counted." : "Play any game. Its time is counted here automatically.");
        return;
    }
    if (d->sums.finished) snprintf(done, sizeof(done), "Finished %d", d->sums.finished);
    dk_tabs(&k, (const char *const[]){"Most played", "Last played", done, "Achievements"}, DASH_LISTS, d->list);
    hours(&k, d);
    year(&k, d);
    if (d->n <= 0) {
        const char *a = "No play time yet", *b = "Play any game. Its time is counted here automatically.";
        if (d->list == DASH_ACHV) games_dash_achv_empty(&a, &b);
        else if (d->list == STATS_DONE) { a = "Nothing finished"; b = "Press Y on a game, then Mark as finished."; }
        dk_empty(&k, (SDL_Rect){6, 262, 1012, 436}, d->list == DASH_ACHV ? "cup" : d->list == STATS_DONE ? "flag" : "clock", a, b);
        list = -1;
        return;
    }
    int vis = games_dash_dots_page(), w = d->n > vis ? 960 : 1000;
    if (list != d->list) { first = 0; list = d->list; }
    ui_scroll_follow(&first, d->sel, vis, d->n);
    for (int i = first; i < d->n && i < first + vis; ++i) {
        int y = TOP + (i - first) * step();
        if (d->list != DASH_ACHV) { row(&k, d, i, y, w); continue; }
        SDL_Rect q = {12, y, w, step() - 8};
        dk_plate(&k, q, 108, i == d->sel, i == d->n - 1);
        games_dash_achv_row(r, k.f, k.th, q, 64, 14, i, i == d->sel);
    }
    if (d->n > vis) rail(&k, d, vis);
}
