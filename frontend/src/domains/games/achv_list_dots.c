/* SPDX-License-Identifier: AGPL-3.0-only */
/* The achievements of one game in the new look: the list with its pictures, a dot for each one, and the chosen one in
 * words. Which is chosen stays in achv_list.c. */
#include "domains/games/achv_list_priv.h"
#include "domains/games/achv_pic.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_time.h"
#include "core/kb.h"
#include "core/ui.h"

#include <stdio.h>

#define TOP 82
static int step(void) { return ui_px(80) < 100 ? ui_px(80) : 100; }
int achv_dots_fits(void) { return (DK_BOT - TOP) / step(); }

static void points(const achv_item_t *a, char *out, size_t cap) { snprintf(out, cap, a->points == 1 ? "1 point" : "%d points", a->points); }

/* One dot each, as large as the tile lets them be; more than 240 are shown in shares. */
static void field(const dk_t *k, const achv_set_t *s, int sel) {
    const int x0 = 664, y0 = 88, w = 336, h = 252;
    int n = s->n < 240 ? s->n : 240, cols = 5;
    if (n < 1) return;
    while ((n + cols - 1) / cols * w / cols > h) ++cols;
    float p = (float)w / (float)cols;
    if (p > 64) p = 64;
    int got = 0, at = sel < n ? sel : n - 1;
    for (int i = 0; i < s->n; ++i) got += s->v[i].at != 0;   /* the unlocked ones come first */
    if (got > n) got = n;
    gd_dots(k, x0, y0, cols, (n + cols - 1) / cols, 0, got, p, 0.62f, k->th->muted);
    gd_dots(k, x0, y0, cols, (n + cols - 1) / cols, got, n, p, 0.56f, k->th->track);
    float big = p * 0.94f;
    int cx = x0 + (int)(((float)(at % cols) + 0.5f) * p), cy = y0 + (int)(((float)(at / cols) + 0.5f) * p);
    draw_disc(k->r, cx, cy, (int)big, k->th->text);
}

void achv_dots_render(app_ctx_t *ctx, SDL_Renderer *r, const achv_set_t *s, const char *title, int sel, int first) {
    dk_t k = gd_kit(ctx, r);
    char v[48], t[200];
    int rh = step(), n = achv_dots_fits(), pic = rh - 24;
    gd_page(&k);
    dk_head(&k, "Achievements", NULL);
    achv_pic_begin();
    for (int i = first; i < s->n && i < first + n; ++i) {
        const achv_item_t *a = &s->v[i];
        SDL_Rect q = {12, TOP + (i - first) * rh, 622, rh - 6};
        points(a, v, sizeof(v));
        dk_row(&k, q, &(dk_row_t){.label = a->title, .sub = a->text, .value = v, .art_w = pic}, i == sel, i == s->n - 1);
        gd_ink_t c = gd_ink(&k, i == sel);
        achv_pic_draw(r, a->badge, !a->at, q.x + 12, q.y + (q.h - pic) / 2, pic, kb_row_focused(i == sel) ? c.off : k.th->surface_2, c.mut);
    }
    dk_tile(&k, (SDL_Rect){646, TOP - 6, 372, 332});
    field(&k, s, sel);
    snprintf(t, sizeof(t), "%d of %d, %s", s->got, s->all, title);
    dk_text(&k, t, 668, 364, 330, 19, 1, FONT_MEDIUM, k.th->muted);
    dk_tile(&k, (SDL_Rect){646, 420, 372, 278});
    if (sel < 0 || sel >= s->n) return;
    const achv_item_t *a = &s->v[sel];
    int y = 440 + dk_title(&k, a->title, 668, 440, 330, 38, 24, 2, k.th->text) + 12;
    char day[40] = "";
    points(a, v, sizeof(v));
    if (a->at > 1) games_day_text((time_t)a->at, day, sizeof(day));
    if (!a->at) snprintf(t, sizeof(t), "Not unlocked yet, %s", v);
    else snprintf(t, sizeof(t), "Unlocked%s%s, %s", day[0] ? " " : "", day, v);
    if (t[9] >= 'A' && t[9] <= 'Z' && day[0]) t[9] = (char)(t[9] + 32);   /* "Unlocked today" */
    y += dk_text(&k, t, 668, y, 330, 19, 2, FONT_MEDIUM, k.th->text) + 10;
    int lines = (690 - y) / (ui_px(19) * 14 / 10);
    if (lines > 0) dk_text(&k, a->text, 668, y, 330, 19, lines, FONT_MEDIUM, k.th->muted);
}
