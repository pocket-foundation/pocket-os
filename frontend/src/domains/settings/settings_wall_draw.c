/* SPDX-License-Identifier: AGPL-3.0-only */
/* The wallpaper picker's drawing: tabs, one large picture with the live clock,
 * its name beside it, a row of small pictures, and the options sheet
 * (docs/ux/lock-wallpaper.md; buttons in settings_wall.c).
 *
 * Memory: the small pictures on screen (at most WP_CACHE, one read per frame)
 * and one large one, read once the focus has rested; until then the small one
 * stands in. Nothing is read or redrawn at rest; all freed on leaving. */
#include "domains/settings/settings_wall.h"
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/settings_dots.h"
#include "core/ui.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/dots.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/motion.h"
#include "core/prefs.h"
#include "core/sprite.h"
#include "core/tabbar.h"

#include <stdio.h>
#include <string.h>

#define WP_CACHE 11   /* Modern: 7 whole, the peeks at both ends, one more while the row slides */
#define REST_MS  150u
#define LEFT_X   32

static struct { int id; SDL_Texture *t; } g_small[WP_CACHE];
static SDL_Texture *g_big;
static int          g_big_id;
static unsigned     g_gen;
static motion_t     g_scroll;
static int          g_scroll_tab = -1, g_reading;   /* g_reading: a small picture was read this frame */

void wallp_draw_reset(void) {
    for (int i = 0; i < WP_CACHE; ++i) {
        if (g_small[i].t) SDL_DestroyTexture(g_small[i].t);
        g_small[i].t = NULL;
        g_small[i].id = 0;
    }
    if (g_big) SDL_DestroyTexture(g_big);
    g_big = NULL;
    g_big_id = 0;
    g_scroll_tab = -1;
}

static int wanted(int id, int from, int to) {
    for (int i = from; i < to && i < wp.n; ++i) if (wp.ids[i] == id) return 1;
    return 0;
}

/* The small picture, or NULL while it is not read yet (then more frames follow). */
static SDL_Texture *small_of(SDL_Renderer *r, int id, int from, int to) {
    int slot = -1;
    for (int i = 0; i < WP_CACHE; ++i) {
        if (g_small[i].id == id) return g_small[i].t;
        if (slot < 0 && (!g_small[i].id || !wanted(g_small[i].id, from, to))) slot = i;
    }
    if (slot < 0) return NULL;
    if (g_reading && !dev_snapshot_active()) { motion_poke(); return NULL; }
    g_reading = 1;
    if (g_small[slot].t) SDL_DestroyTexture(g_small[slot].t);
    g_small[slot].t = wall_thumb(r, id);
    g_small[slot].id = id;   /* a missing file is remembered: no retry per frame */
    return g_small[slot].t;
}

/* Round corners on an opaque picture: the case colour over them. */
static void round_off(SDL_Renderer *r, SDL_Rect q, int rad, SDL_Color bg) {
    draw_ring(r, q.x - 8, q.y - 8, q.w + 16, q.h + 16, rad + 8, 8, bg);
}

static const char *label_of(int id) { return id == WP_ADD ? "Add a photo" : wall_name(id); }

/* plain, add a photo, a missing file: an icon on a flat tile. */
static void flat_tile(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int id, int named) {
    const theme_t *th = app_theme(ctx);
    int px = ui_console() ? ui_m()->meta_px : 16, cy = q.y + q.h / 2 - (named ? px * 3 / 4 : 0);
    draw_rrect(r, q.x, q.y, q.w, q.h, 14, id == WALL_PLAIN ? (SDL_Color){6, 6, 8, 255} : th->surface);
    sprite_icon(r, id == WALL_PLAIN ? ICON_LOCK : id == WP_ADD ? ICON_PLUS : ICON_INFO, named ? 32 : 48, q.x + q.w / 2, cy, th->text);
    if (!named) return;
    while (px > 16 && font_measure(app_font(ctx), label_of(id), px, FONT_MEDIUM) > q.w - 12) --px;
    char fit[32];
    snprintf(fit, sizeof(fit), "%s", label_of(id));
    int w = font_measure(app_font(ctx), fit, px, FONT_MEDIUM), x = w < q.w - 8 ? q.x + (q.w - w) / 2 : q.x + 4;
    font_draw_ellipsis(app_font(ctx), r, fit, x, kb_ty(cy + 20 + px * 3 / 4, px), q.w - 8, px, FONT_MEDIUM, th->muted);
}

static void thumb(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int i, int from, int to) {
    const theme_t *th = app_theme(ctx);
    int id = wp.ids[i];
    SDL_Texture *t = id > 0 && id != WALL_PLAIN ? small_of(r, id, from, to) : NULL;
    if (t) {
        SDL_RenderCopy(r, t, NULL, &q);
        round_off(r, q, 14, th->bg);
    } else if (id == WP_ADD || id == WALL_PLAIN || !wall_readable(id)) flat_tile(ctx, r, q, id, 1);
    else draw_rrect(r, q.x, q.y, q.w, q.h, 14, th->surface);
    if (id != wall_current()) return;
    int cx = q.x + q.w - 20, cy = q.y + 20;   /* in use */
    draw_disc(r, cx, cy, 28, th->inv_fill);
    if (ui_dots()) dots_pic(r, "tick", cx, cy, 2, th->inv_fg, DOTS_CENTER); else kb_check(r, cx, cy, 18, th->inv_fg);
}

static void strip(app_ctx_t *ctx, SDL_Renderer *r, int y, int w, int h, int gap) {
    int sel = wp.sel[wp.tab], pitch = w + gap, vis = (SCREEN_W - 2 * LEFT_X + gap) / pitch;
    ui_scroll_follow(&wp.first[wp.tab], sel, vis, wp.n);
    if (g_scroll_tab != wp.tab) { motion_set(&g_scroll, (float)(wp.first[wp.tab] * pitch)); g_scroll_tab = wp.tab; }
    int off = motion_follow(&g_scroll, wp.first[wp.tab] * pitch, MO_SCROLL);
    int from = off / pitch, to = from + vis + 2;   /* one more peeks in at the right */
    if (to > wp.n) to = wp.n;
    if (from > 0 && off % pitch < LEFT_X) --from;
    g_reading = 0;
    for (int k = from; k <= to; ++k) {   /* the focused one last: it stands over its neighbours */
        int i = k < to ? k : sel;
        if (k < to && k == sel) continue;
        SDL_Rect q = {LEFT_X + i * pitch - off, y, w, h};
        if (i == sel) q = kb_pic_rect(q.x, q.y, q.w, q.h, SCREEN_H - HINTBAR_H - y - h);
        thumb(ctx, r, q, i, from, to);
        if (i == sel) kb_focus_bar(r, app_theme(ctx), q.x, q.y + q.h, q.w);
    }
}

static void large(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int id) {
    const theme_t *th = app_theme(ctx);
    if (id == WP_ADD) { flat_tile(ctx, r, q, id, 0); return; }
    if (id != g_big_id) {
        int rested = !wp.moved || SDL_GetTicks() - wp.moved >= REST_MS || dev_snapshot_active();
        if (rested) {
            if (g_big) SDL_DestroyTexture(g_big);
            g_big = id == WALL_PLAIN ? NULL : wall_texture(r, id);
            g_big_id = id;
        } else motion_poke();   /* frames until it is read */
    }
    SDL_Texture *t = g_big_id == id ? g_big : NULL;
    for (int i = 0; !t && i < WP_CACHE; ++i) if (g_small[i].id == id) t = g_small[i].t;
    if (t) {
        SDL_RenderCopy(r, t, NULL, &q);
        round_off(r, q, 24, th->bg);
    } else if (id != WALL_PLAIN && !wall_readable(id)) { flat_tile(ctx, r, q, id, 0); return; }
    else draw_rrect(r, q.x, q.y, q.w, q.h, 24, id == WALL_PLAIN ? (SDL_Color){6, 6, 8, 255} : th->surface);
    char hm[16];
    clock_hm(hm, sizeof(hm), prefs_get()->time_24h);
    if (ui_dots()) {   /* as on its lock screen */
        float p = 7.2f * (float)q.w / (float)dots_text_w(hm, 10);
        SDL_Color ink = {0xF0, 0xE8, 0xD9, 255};
        int w = dots_text_w(hm, p), x = q.x + (q.w - w) / 2, y = q.y + q.h * 28 / 100;
        char *colon = strchr(hm, ':'), upto[8];
        if (!colon) { dots_text(r, hm, x, y, p, ink, DOTS_LEFT); return; }
        dots_text(r, colon + 1, x + w, y, p, ink, DOTS_RIGHT);
        snprintf(upto, sizeof(upto), "%.*s", (int)(colon - hm) + 1, hm);
        int cx = x + dots_text_w(upto, p);
        *colon = 0;
        dots_text(r, hm, x, y, p, ink, DOTS_LEFT);
        dots_text(r, ":", cx, y, p, DOTS_LIVE, DOTS_RIGHT);
        return;
    }
    int px = q.w * (ui_console() ? 208 : 184) / SCREEN_W, cs = font_disp(app_font(ctx), FD_CLOCK, FONT_MEDIUM);
    int cw = font_measure_tnum(app_font(ctx), hm, px, cs), cy = q.y + q.h * (ui_console() ? 292 : 300) / SCREEN_H;
    font_draw_tnum(app_font(ctx), r, hm, q.x + (q.w - cw) / 2, kb_ty(cy, px), px, cs, (SDL_Color){244, 244, 248, 255});
}

static void facts(app_ctx_t *ctx, SDL_Renderer *r, int x, SDL_Rect pic, int id) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int w = SCREEN_W - LEFT_X - x, tp = m->console ? m->title_px : 30, bp = m->console ? m->tab_px : 20;
    int y = pic.y + tp * 9 / 10, set = wall_set_of(id);
    char line[64], mode[40];
    font_draw_ellipsis(f, r, label_of(id), x, kb_ty(y, tp), w, tp, FONT_SEMIBOLD, th->text);
    y += tp / 2 + bp + 4;
    if (id == WP_ADD) snprintf(line, sizeof(line), "One of yours, cropped to fit");
    else if (id == WALL_PLAIN) snprintf(line, sizeof(line), "Just a dark screen");
    else if (id == WALL_CUSTOM) snprintf(line, sizeof(line), "From your photos");
    else if (wp.tab == WALL_TAB_YOURS) snprintf(line, sizeof(line), "%s", wall_tab_name(set));
    else snprintf(line, sizeof(line), "%s \xC2\xB7 %d of %d", wall_tab_name(set), wp.sel[wp.tab] + 1, wp.n);
    int lines = kb_wrap(r, f, line, x, y - bp * 2 / 3, w, bp, bp * 4 / 3, 2, FONT_MEDIUM, th->muted);
    y += (lines - 1) * bp * 4 / 3 + bp * 2;
    if (id == wall_current()) {
        if (ui_dots()) dots_pic(r, "tick", x + bp / 2 + 2, y, 3, th->text, DOTS_CENTER); else kb_check(r, x + bp / 2 + 2, y, bp + 4, th->accent_ink);
        font_draw(f, r, "In use", x + bp + 16, kb_ty(y, bp), bp, FONT_SEMIBOLD, th->text);
    }
    y = pic.y + pic.h - bp * 3 / 2;
    font_draw_ellipsis(f, r, wall_daily_name(wall_daily(), mode, sizeof(mode)), x, kb_ty(y, bp), w, bp, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(f, r, "New one every day", x, kb_ty(y - bp * 3 / 2, bp), w, bp, FONT_MEDIUM, th->muted);
}

void wallp_page_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    const ui_metrics_t *m = ui_m();
    if (g_gen != wall_gen()) { wallp_draw_reset(); g_gen = wall_gen(); }   /* "my photo" may be another picture now */
    /* The plain case colour, so the wallpaper in use does not disturb the one being judged. */
    draw_rect(r, 0, TOPBAR_H, SCREEN_W, SCREEN_H - TOPBAR_H - HINTBAR_H, th->bg);
    if (ui_dots()) settings_dots_page(ctx, r, "Wallpaper", NULL);
    int ty = m->console ? TOPBAR_H + 12 : KB_TABS_Y, py = ty + m->tabs_h + 14;
    int w = m->console ? 144 : 124, h = w * 3 / 4, y = SCREEN_H - HINTBAR_H - 28 - h - (m->console ? 0 : -5);
    int ph = y - (m->console ? 38 : 36) - py, pw = ph * 4 / 3;
    if (pw > (m->console ? 480 : 540)) { pw = m->console ? 480 : 540; ph = pw * 3 / 4; }
    tabbar_item_t tabs[WALL_TAB_N];
    for (int i = 0; i < WALL_TAB_N; ++i) tabs[i] = (tabbar_item_t){wall_tab_name(wall_tab_at(i)), -1};
    int id = wallp_focus();
    tabbar_render(r, app_font(ctx), th, ty, TABBAR_PILLS, tabs, WALL_TAB_N, wall_tab_pos(wp.tab), NULL);   /* more than fit: the row moves with the chosen one */
    SDL_Rect pic = {LEFT_X, py, pw, ph};
    strip(ctx, r, y, w, h, m->console ? 18 : 15);   /* first: the large picture may borrow a small one */
    large(ctx, r, pic, id);
    facts(ctx, r, LEFT_X + pw + 36, pic, id);
}

void wallp_sheet_render(app_ctx_t *ctx, SDL_Renderer *r) {
    int rh = ui_console() ? ui_m()->row_h_sm : 68, pitch = rh + 6, n = wallp_rows(), h = PNL_HEAD + n * pitch + 14;
    int y = ui_centre_y(h);
    char mode[40];
    kb_panel(r, app_theme(ctx), PNL_X, y, PNL_W, h);
    font_draw_ellipsis(app_font(ctx), r, "Wallpaper", PNL_X + 28, kb_ty(y + PNL_HEAD / 2 + 4, pn_title_px()), PNL_W - 56, pn_title_px(),
                       FONT_SEMIBOLD, app_theme(ctx)->text);
    ctrl_row_t rows[WPR_N] = {
        [WPR_DAILY] = {.label = "New one every day", .sub = "A different picture each day", .value = wall_daily_name(wall_daily(), mode, sizeof(mode))},
        [WPR_PHOTO] = {.label = wall_custom_exists() ? "Choose another photo" : "Add a photo", .sub = "One of yours, cropped to fit", .kind = 2},
        [WPR_PLAIN] = {.label = "Plain", .sub = "No picture, just a dark screen", .kind = 3},
        [WPR_REMOVE] = {.label = "Remove from Yours", .sub = "It stays in its collection", .kind = 3},
    };
    if (wallp_focus() == WALL_CUSTOM)
        rows[WPR_REMOVE] = (ctrl_row_t){.label = wp.armed ? ui_ab("Press A again to remove") : "Remove my photo", .sub = "The photo itself stays in Photos", .kind = 3, .danger = 1};
    for (int i = 0; i < n; ++i) ctrl_row_h(ctx, r, y + PNL_HEAD + i * pitch, rh, &rows[i], i == wp.row);
}
