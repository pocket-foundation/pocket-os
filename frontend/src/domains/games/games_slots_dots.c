/* SPDX-License-Identifier: AGPL-3.0-only */
/* Save state and Load state in the new look: the picture large, all saves as small ones beside it, and a line of dots
 * from now to a year ago with a column where a save is. What the buttons do stays in games_slots.c. */
#include "domains/games/games_slots_priv.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_pause_priv.h"
#include "domains/games/games_state.h"
#include "core/clock.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"

#include <math.h>
#include <stdio.h>

#define COLS 72
static const SDL_Rect BIG = {6, 6, 628, 564}, PIC = {18, 18, 604, 424}, ARMED = {18, 454, 604, 104};
static motion_t g_scroll;
static int      g_row0;
static signed char g_at[1024];   /* the column of each save on the line, -1 = not on it */

static int column(time_t t) {
    long long d = (long long)clock_now() - (long long)t;
    if (t < CLOCK_VALID_EPOCH || !clock_valid()) return -1;
    double h = d > 0 ? (double)d / 3600.0 : 0;
    int c = (int)(log1p(h) / log1p(8760) * (COLS - 1) + 0.5);
    return c > COLS - 1 ? COLS - 1 : c;
}

/* The files' times are asked once when the list changes, not in every picture. */
void gs_dots_list(const int *ids, int n, int fresh) {
    for (int i = 0; i < n && i < (int)sizeof(g_at); ++i) g_at[i] = (signed char)column(games_state_time(ids[i]));
    if (fresh) { g_scroll.init = 0; g_row0 = 0; }
}

static void line(const dk_t *k, const gs_view_t *v) {
    static const struct { const char *s; int h; } mark[] = {{"Now", 0}, {"A day", 24}, {"A week", 168}, {"A month", 720}, {"A year", 8760}};
    const theme_t *th = k->th;
    char on[COLS] = {0};
    float p = 13.3f;
    int x = 33, y = 594, px = ui_px(18) < 21 ? ui_px(18) : 21;
    dk_tile(k, (SDL_Rect){6, 582, 1012, 116});
    dots_field(k->r, x, y, COLS, 4, 0, p, 0.62f, th->track, th->track);
    for (int i = 0; i < v->n && i < (int)sizeof(g_at); ++i) if (g_at[i] >= 0 && games_state_used(v->ids[i])) on[(int)g_at[i]] = 1;
    for (int c = 0; c < COLS; ++c) if (on[c]) gd_dots(k, x + (int)((float)c * p + 0.5f), y, 1, 4, 0, 4, p, 0.8f, th->muted);
    int sel = v->cell < (int)sizeof(g_at) && games_state_used(v->sel) ? g_at[v->cell] : -1;
    if (v->save && !v->arm) gd_dots(k, x, y, 1, 4, 0, 4, p, 0.98f, DOTS_LIVE);   /* where a new save would stand */
    if (sel >= 0) gd_dots(k, x + (int)((float)sel * p + 0.5f), y, 1, 4, 0, 4, p, 0.98f, th->text);
    for (int i = 0; i < 5; ++i) {
        int cx = x + (int)((log1p(mark[i].h) / log1p(8760) * (COLS - 1) + 0.5) * p), w = font_measure(k->f, mark[i].s, px, FONT_MEDIUM);
        font_draw(k->f, k->r, mark[i].s, i == 0 ? x : i == 4 ? x + (int)(COLS * p) - w : cx - w / 2, kb_ty(674, px), px, FONT_MEDIUM, th->muted);
    }
}

static void big(const dk_t *k, const gs_view_t *v) {
    const theme_t *th = k->th;
    char when[48], ago[32], s[96];
    int used = games_state_used(v->sel), cheats = 0, wait = 0, busy = games_state_busy() && games_state_busy_slot() == v->sel;
    dk_tile(k, BIG);
    SDL_Texture *t = v->save ? gp_dots_game(k, gp_stage_gen()) : games_state_thumb(k->r, v->sel, &cheats, &wait);
    if (t) gd_fill(k, t, NULL, PIC, 12, th->surface);
    else {
        draw_rrect(k->r, PIC.x, PIC.y, PIC.w, PIC.h, 12, th->surface_2);
        if (!wait) dots_text(k->r, "No picture", PIC.x + PIC.w / 2, PIC.y + PIC.h / 2 - 24, 4, th->muted, DOTS_CENTER);
    }
    if (v->save) gd_word(k, "Now", 34, 34, 1);
    else if (cheats) gd_word(k, "Cheats were on", 34, 34, 0);
    if (v->arm) {
        SDL_Color c = kb_armed_row(k->r, th, ARMED.x, ARMED.y, ARMED.w, ARMED.h, 0);
        int del = v->arm == GS_ARM_DELETE;
        dk_text(k, ui_ab(del ? "X again deletes it" : "A again saves over it"), ARMED.x + 20, ARMED.y + 18, ARMED.w - 40, 28, 1, FONT_SEMIBOLD, c);
        dk_text(k, del ? "A deleted spot does not come back" : "The spot that was here is gone then", ARMED.x + 20, ARMED.y + 62, ARMED.w - 40, 20, 1, FONT_MEDIUM, c);
        return;
    }
    if (busy) snprintf(when, sizeof(when), games_state_busy() == GST_EV_LOADED ? "Loading\xE2\x80\xA6" : "Saving\xE2\x80\xA6");
    else games_state_when(v->sel, when, sizeof(when));
    gd_ago((long long)games_state_time(v->sel), ago, sizeof(ago));
    int h = dk_title(k, v->name, 32, 456, 576, 38, 30, 1, th->text), y = 456 + h + 4, px = 20;
    snprintf(s, sizeof(s), "%s%s%s", when, !busy && used && ago[0] ? ", " : "", !busy && used ? ago : "");
    if (used || busy) { h = dk_text(k, s, 32, y, 576, px, 1, FONT_MEDIUM, th->text); y += h + 2; }
    const char *say = v->sel == GST_CHEATS && !v->save ? "Loading it turns cheats off"
        : v->sel == GST_FRESH ? "Your spot from before you started fresh" : v->sel == GST_RESET ? "Your spot from before the last reset"
        : v->sel == GST_AUTO ? "Saved when you last quit" : !v->save ? NULL : used ? "Saving here takes its place" : "Menu and Y make a quick save while you play";
    if (say && y + ui_px(px) < BIG.y + BIG.h) dk_text(k, say, 32, y, 576, px, 1, FONT_MEDIUM, th->muted);
}

static void cell(const dk_t *k, const gs_view_t *v, int slot, int x, int y) {
    const theme_t *th = k->th;
    int foc = slot == v->sel, used = games_state_used(slot), wait = 0, px = ui_px(18) < 22 ? ui_px(18) : 22;
    gd_ink_t c = gd_ink(k, foc);
    SDL_Color bg = kb_row_focused(foc) ? th->inv_fill : th->surface, mat = kb_row_focused(foc) ? c.off : th->surface_2;
    SDL_Rect p = {x + 8, y + 8, 166, 124};
    char s[40];
    draw_rrect(k->r, x, y, 182, 184, 18, bg);
    SDL_Texture *t = games_state_thumb(k->r, slot, NULL, &wait);
    if (t) gd_fill(k, t, NULL, p, 12, bg);
    else {
        draw_rrect(k->r, p.x, p.y, p.w, p.h, 12, mat);
        if (!used) gd_plus(k, p.x + p.w / 2, p.y + p.h / 2, 7, c.mut);
    }
    if (slot >= GST_QUICK) { gd_ago((long long)games_state_time(slot), s, sizeof(s)); if (!s[0]) snprintf(s, sizeof(s), "Quick save"); }
    else gs_name(slot, s, sizeof(s));
    gd_center(k, s, x + 91, y + 158, 170, px, FONT_SEMIBOLD, used || foc ? c.ink : c.mut);
}

void gs_dots_render(app_ctx_t *ctx, SDL_Renderer *r, const gs_view_t *v) {
    dk_t k = gd_kit(ctx, r);
    if (v->n <= 0) {
        dk_empty(&k, (SDL_Rect){6, 6, 1012, 692}, "flag", "Nothing saved yet",
                 "Menu and Y make a quick save while you play. When you leave a game, its spot is saved automatically.");
        return;
    }
    int rows = (v->n + 1) / 2, row = v->cell / 2;
    if (row < g_row0) g_row0 = row;
    if (row > g_row0 + 2) g_row0 = row - 2;
    if (g_row0 > rows - 3) g_row0 = rows > 3 ? rows - 3 : 0;
    int sy = motion_follow(&g_scroll, g_row0 * 192, MO_SCROLL);
    games_thumbs_begin();
    SDL_Rect clip = {640, 0, SCREEN_W - 640, 582};
    big(&k, v);
    SDL_RenderSetClipRect(r, &clip);
    for (int i = sy / 192 * 2; i < v->n && 6 + i / 2 * 192 - sy < 582; ++i) cell(&k, v, v->ids[i], 646 + i % 2 * 190, 6 + i / 2 * 192 - sy);
    SDL_RenderSetClipRect(r, NULL);
    games_thumbs_end();
    line(&k, v);
}
