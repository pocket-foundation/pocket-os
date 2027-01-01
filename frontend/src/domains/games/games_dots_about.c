/* SPDX-License-Identifier: AGPL-3.0-only */
/* The page About this game in the new look (games_dots_about.h): its cover and when it was played at the left, its name and
 * everything known at the right, its play record and its achievements under that. */
#include "core/dots.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/ui.h"
#include "domains/games/games_days.h"
#include "domains/games/games_dots_about.h"

#include <stdio.h>
#include <string.h>

void gd_about_months(about_t *a, const char *folder, const char *rel) {
    int today = games_days_today();
    memset(a->month, 0, sizeof(a->month));
    a->last_month = -1;
    if (today <= 0) return;
    enum { DAYS = 366 };
    long long d[DAYS], sec[12] = {0};
    int now = games_days_ymd(today) / 100, m = now / 100 * 12 + now % 100 - 1;
    a->last_month = m % 12;
    if (!rel || games_days_range(folder, rel, today - DAYS + 1, DAYS, d) <= 0) return;
    for (int i = 0; i < DAYS; ++i) {
        if (d[i] <= 0) continue;
        int ym = games_days_ymd(today - DAYS + 1 + i) / 100, at = 11 - (m - (ym / 100 * 12 + ym % 100 - 1));
        if (at >= 0) sec[at] += d[i];
    }
    for (int i = 0; i < 12; ++i) a->month[i] = (int)((sec[i] + 59) / 60);
}

static void left(const dk_t *k, const about_t *a) {
    const theme_t *th = k->th;
    int px = ui_px(20), max = 0, w = 264, h = 264;
    dk_tile(k, (SDL_Rect){6, 6, 372, 692});
    const SDL_Rect box = {42, 28, 300, 330};
    gd_state_t st = a->rom ? gd_cover(k, a->rom, box, 14, 0, th->surface, NULL) : GD_NONE;
    if (st != GD_COVER) {
        if (a->rom) gd_size(k->r, a->rom, box.w, box.h, 0, &w, &h);
        const SDL_Rect q = {box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h};
        if (st == GD_NONE && a->con >= 0) gd_tag_box(k->r, th, q, 14, a->con);
        else draw_rrect(k->r, q.x, q.y, w, h, 14, th->surface_2);
    }
    if (a->con >= 0) {
        dots_caps(k->r, gd_tag(a->con), 34, 386, 5, th->text, DOTS_LEFT);
        font_draw_ellipsis(k->f, k->r, games_wall_label(a->con), 36, kb_ty(446, px), 320, px, FONT_MEDIUM, th->muted);
    }
    for (int i = 0; i < 12; ++i) if (a->month[i] > max) max = a->month[i];
    const char *s = a->plays < 1 ? "Never played" : max || a->last_month < 0 ? "When you played it" : "Played more than a year ago";
    font_draw_ellipsis(k->f, k->r, s, 36, kb_ty(490, px), 320, px, FONT_SEMIBOLD, th->text);
    dk_sky(k, 34, 510, a->month, 12, max > 0 ? max : 1, 6, 26, -1);
    if (a->last_month < 0) return;
    for (int i = 0; i < 12; ++i) {
        const char m[2] = {"JFMAMJJASOND"[(a->last_month + 1 + i) % 12], 0};
        font_draw_center(k->f, k->r, m, 34 + i * 26 + 13, kb_ty(680, 16), 16, FONT_MEDIUM, i == 11 ? th->text : th->muted);
    }
}

static int facts(const dk_t *k, const about_t *a) {
    const theme_t *th = k->th;
    int px = ui_px(20), rh = ui_px(33), lh = px * 124 / 100, vx = 418 + ui_px(142), y, i;
    dk_tile(k, (SDL_Rect){390, 6, 628, 436});
    y = 32 + dk_title(k, a->title, 418, 32, 576, 56, 32, 2, th->text) + 18;
    for (i = a->nrec + a->top; i < a->n; ++i) {
        const about_row_t *w = &a->row[i];
        int more = kb_wrap(NULL, k->f, w->value, 0, 0, 992 - vx, px, lh, 2, FONT_MEDIUM, th->text) - 1;
        if (y + rh + more * lh > 434) break;
        font_draw(k->f, k->r, w->label, 418, kb_ty(y + rh / 2, px), px, FONT_MEDIUM, th->muted);
        kb_wrap(k->r, k->f, w->value, vx, kb_ty(y + rh / 2, px), 992 - vx, px, lh, 2, FONT_MEDIUM, th->text);
        y += rh + more * lh;
    }
    return a->n - i;
}

static void record(const dk_t *k, const about_t *a, int w) {
    int n = a->nrec + 1, cols = w > 400 && n > 3 ? 2 : 1, per = (n + cols - 1) / cols, step = 224 / per, cw = (w - 40 - (cols - 1) * 40) / cols;
    dk_tile(k, (SDL_Rect){390, 454, w, 244});
    if (n == 1 && a->rom && a->plays < 1) { dk_say(k, "Not played yet", 420, 500, w - 50, 7, 5, 2, k->th->text); return; }
    if (step > ui_px(62)) step = ui_px(62);
    for (int i = 0; i < n; ++i)
        dk_fact(k, 410 + i / per * (cw + 40), 464 + i % per * step + step / 2, cw, i ? a->row[i - 1].label : a->rom ? "Play time" : "Not on the card", i ? a->row[i - 1].value : a->time);
}

static void medals(const dk_t *k, const about_t *a) {
    char s[24];
    int px = ui_px(22), sp = ui_px(20), all = a->of < 20 ? a->of : 20, n = a->of <= 20 ? a->got : (int)((long)a->got * 20 / a->of);
    if (a->got > 0 && n < 1) n = 1;
    dk_tile(k, (SDL_Rect){710, 454, 308, 244});
    snprintf(s, sizeof(s), "%d", a->got);
    dots_text(k->r, s, 732, 478, 7, k->th->text, DOTS_LEFT);
    int x = 732 + dots_text_w(s, 7) + 22;
    snprintf(s, sizeof(s), "of %d", a->of);
    font_draw(k->f, k->r, s, x, kb_ty(516, px), px, FONT_SEMIBOLD, k->th->muted);
    if (all > 10) {
        dots_field(k->r, 726, 560, 10, 1, n, 27, 0.76f, k->th->text, k->th->track);
        dots_field(k->r, 726, 587, all - 10, 1, n - 10, 27, 0.76f, k->th->text, k->th->track);
    } else dots_field(k->r, 726, 574, all, 1, n, 27, 0.76f, k->th->text, k->th->track);
    font_draw_ellipsis(k->f, k->r, "Achievements", 732, kb_ty(654, sp), 270, sp, FONT_MEDIUM, k->th->muted);
}

int gd_about_render(const dk_t *k, const about_t *a) {
    draw_rect(k->r, 0, 0, SCREEN_W, DK_BOT, k->th->bg);
    left(k, a);
    record(k, a, a->of > 0 ? 308 : 628);
    if (a->of > 0) medals(k, a);
    return facts(k, a);
}
