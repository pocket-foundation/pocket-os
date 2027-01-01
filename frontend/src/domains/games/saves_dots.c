/* SPDX-License-Identifier: AGPL-3.0-only */
/* Emulation settings in the new look, save states: the games that have some, one game's saves as pictures, and the
 * clean-up with a dot for every save, red for what would go (saves_app.h). */
#include "domains/games/saves_priv.h"
#include "domains/games/achv_off_tab.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_bios_all.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_sys_all.h"
#include "domains/games/games_wall.h"

#include <stdio.h>
#include <string.h>

#define LOW_BYTES (512LL << 20)

static int step(void) { return ui_px(84) < 104 ? ui_px(84) : 104; }
int saves_dots_page(void) { return (DK_BOT - 74) / step(); }

/* ---- the games ---- */

static void row(const dk_t *k, const save_game_t *s, SDL_Rect q, int foc, int last, int by_time) {
    gd_ink_t c = gd_ink(k, foc);
    int on = kb_row_focused(foc), cy = q.y + q.h / 2, x = q.x + 116, rx = q.x + q.w - 18, px = ui_px(22), sp = ui_px(18), vp = ui_px(18);
    SDL_Color face = on ? k->th->inv_fill : k->th->bg;
    SDL_Rect pic = {q.x + 10, cy - 33, 88, 66};
    char n[24], v[32];
    dk_plate(k, q, x, foc, last);
    if (s->rom) gd_app_cover(k, s->rom, pic, 12, on ? c.off : k->th->surface_2, face, 0);
    else {
        draw_rrect(k->r, pic.x, pic.y, pic.w, pic.h, 12, on ? c.off : k->th->surface_2);
        if (s->con >= 0) dots_caps(k->r, games_lib_console(s->con)->tag, pic.x + 44, cy - 8, 2.4f, c.mut, DOTS_CENTER);
    }
    saves_count(s->n, n, sizeof(n));
    if (by_time) gd_ago((long long)s->last, v, sizeof(v)); else v[0] = '\0';
    if (!v[0]) saves_bytes(s->bytes, v, sizeof(v));
    int nw = font_measure(k->f, n, vp, FONT_MEDIUM), vw = font_measure(k->f, v, vp, FONT_MEDIUM), w = rx - (nw > vw ? nw : vw) - 16 - x;
    gd_right(k, n, rx, cy - sp * 6 / 10 - 1, vp, FONT_MEDIUM, c.ink);
    gd_right(k, v, rx, cy + px * 6 / 10 + 1, vp, FONT_MEDIUM, c.mut);
    font_draw_ellipsis(k->f, k->r, s->title, x, kb_ty(cy - sp * 6 / 10 - 1, px), w, px, FONT_SEMIBOLD, s->rom ? c.ink : c.mut);
    font_draw_ellipsis(k->f, k->r, !s->rom ? "Not on the card" : s->con >= 0 ? games_wall_label(s->con) : s->folder, x, kb_ty(cy + px * 6 / 10 + 1, sp), w, sp, FONT_MEDIUM, c.mut);
}

static void games(const dk_t *k, const save_set_t *s, const saves_view_t *v) {
    static int first;
    const theme_t *th = k->th;
    char t[32], b[24], f[80];
    int vis = saves_dots_page(), low = s->free_bytes >= 0 && s->free_bytes < LOW_BYTES;
    ui_scroll_follow(&first, v->game, vis, s->n);
    for (int i = first; i < s->n && i < first + vis; ++i)
        row(k, &s->v[i], (SDL_Rect){12, 74 + (i - first) * step(), 622, step() - 8}, i == v->game, i == s->n - 1, v->by_time);

    dk_tile(k, (SDL_Rect){646, 76, 372, 308});
    snprintf(t, sizeof(t), "%d", s->saves);
    dots_text(k->r, t, 666, 96, 8, th->text, DOTS_LEFT);
    dk_text(k, s->saves == 1 ? "save state in all" : "save states in all", 668, 200, 330, 20, 1, FONT_SEMIBOLD, th->muted);
    double all = (double)s->bytes + (double)(s->free_bytes > 0 ? s->free_bytes : 0);
    int lit = all > 0 ? (int)((double)s->bytes / all * 80) : 0;
    if (lit < 1) lit = 1;
    gd_dots(k, 662, 244, 20, 4, 0, 80, 17, 0.72f, th->track);
    gd_dots(k, 662, 244, 20, 4, 0, lit, 17, 0.76f, th->text);
    saves_bytes(s->bytes, t, sizeof(t));
    saves_bytes(s->free_bytes, b, sizeof(b));
    if (low) snprintf(f, sizeof(f), "%s, the card is almost full", t);
    else snprintf(f, sizeof(f), s->free_bytes >= 0 ? "%s, %s free" : "%s", t, b);
    dk_text(k, f, 668, 332, 336, low ? 18 : 20, 1, FONT_SEMIBOLD, low ? th->text : th->muted);

    const save_game_t *g = saves_game();
    dk_tile(k, (SDL_Rect){646, 396, 372, 302});
    if (g && g->rom) gd_app_cover(k, g->rom, (SDL_Rect){658, 408, 348, 278}, DK_PIC_R, th->surface_2, th->surface, 0);
    else if (g && g->con >= 0) dots_caps(k->r, games_lib_console(g->con)->tag, 832, 520, 8, th->muted, DOTS_CENTER);
}

/* ---- one game's saves ---- */

static void kind_of(int slot, char *out, size_t cap) {
    const char *k = slot >= GST_QUICK ? "" : slot == GST_AUTO ? "Automatic" : slot == GST_RESET ? "Before reset"
                  : slot == GST_CHEATS ? "Before cheats" : slot == GST_FRESH ? "Skipped" : NULL;
    if (k) snprintf(out, cap, "%s", k);
    else snprintf(out, cap, "Slot %d", slot);
}

static void cell(const dk_t *k, const save_game_t *g, int i, int x, int y, int foc) {
    const theme_t *th = k->th;
    const save_file_t *s = &g->f[i];
    int armed = foc && saves_view()->armed, wait, ap = ui_px(20) < 26 ? ui_px(20) : 26, bp = ui_px(18) < 23 ? ui_px(18) : 23, in = foc ? 0 : 8;
    SDL_Rect q = {x + in, y + in, 244 - 2 * in, 183 - 2 * in};
    char p[900], when[40], kind[24], size[24], sub[64];
    saves_path(g, s->slot, p, sizeof(p));
    SDL_Texture *t = games_thumb(k->r, p, NULL, &wait);
    if (t) gd_fill(k, t, NULL, q, DK_PIC_R, th->bg);
    else {
        draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_PIC_R, th->surface);
        if (!wait) gd_center(k, "No picture", q.x + q.w / 2, q.y + q.h / 2, q.w - 20, bp, FONT_MEDIUM, th->muted);
    }
    if (!foc) gd_dim_box(k, q);
    else if (!armed) dk_bar(k, x, y + 189, 244);
    if (!games_state_time_text(s->at, when, sizeof(when))) snprintf(when, sizeof(when), "Save %d", g->n - i);   /* the clock was not set */
    kind_of(s->slot, kind, sizeof(kind));
    saves_bytes(s->bytes, size, sizeof(size));
    snprintf(sub, sizeof(sub), "%s%s%s", kind, kind[0] ? ", " : "", size);
    int ty = y + 200 + ap / 2, h = ap + bp + 20;
    if (armed) draw_rrect(k->r, x, y + 191, 244, h, 14, th->danger);
    font_draw_ellipsis(k->f, k->r, armed ? "Press X again" : when, x + 10, kb_ty(ty, ap), 228, ap, FONT_SEMIBOLD, armed ? th->danger_fg : foc ? th->text : th->muted);
    font_draw_ellipsis(k->f, k->r, armed ? "To delete this save" : sub, x + 10, kb_ty(ty + (ap + bp) / 2 + 5, bp), 228, bp, FONT_MEDIUM, armed ? th->danger_fg : th->muted);
}

static void saves(const dk_t *k, const save_game_t *g, int sel) {
    static int row0;
    char n[24], b[24], s[64];
    int pitch = 183 + 26 + (ui_px(20) < 26 ? ui_px(20) : 26) + (ui_px(18) < 23 ? ui_px(18) : 23) + 14, vis = (DK_BOT - 78 + 14) / pitch, rows = (g->n + SAVES_COLS - 1) / SAVES_COLS, px = ui_px(19);
    saves_count(g->n, n, sizeof(n));
    saves_bytes(g->bytes, b, sizeof(b));
    snprintf(s, sizeof(s), "%s, %s", n, b);
    int w = font_measure(k->f, s, px, FONT_MEDIUM);
    gd_right(k, s, 1004, 40, px, FONT_MEDIUM, k->th->muted);
    dk_title(k, g->title, 20, 14, 1004 - 40 - w, 40, 26, 1, k->th->text);
    ui_scroll_follow(&row0, sel / SAVES_COLS, vis, rows);
    games_thumbs_begin();
    for (int i = row0 * SAVES_COLS; i < g->n && i < (row0 + vis) * SAVES_COLS; ++i)
        cell(k, g, i, 12 + i % SAVES_COLS * 252, 78 + (i / SAVES_COLS - row0) * pitch, i == sel && !kb_focus_suppressed());
    games_thumbs_end();
}

/* ---- Y ---- */

void saves_dots_sheet(app_ctx_t *ctx, SDL_Renderer *r, const save_game_t *g, const saves_menu_t *m) {
    dk_t k = gd_kit(ctx, r);
    const theme_t *th = k.th;
    int h = ui_px(78) < 96 ? ui_px(78) : 96, what = m->what[m->y], gone = 0, cols = 12, q = 0;
    float p = 28;
    gd_page(&k);
    dk_head(&k, "Clean up", g->title);
    for (int i = 0; i < m->n; ++i) {
        int arm = m->armed && i == m->y;
        SDL_Rect b = {12, 78 + i * (h + 6), 622, h};
        if (arm) {
            draw_rrect(r, b.x, b.y, b.w, b.h, 18, th->danger);
            gd_center(&k, ui_ab("Press A again to delete"), b.x + b.w / 2, b.y + b.h / 2, b.w - 30, ui_px(22), FONT_SEMIBOLD, th->danger_fg);
            continue;
        }
        const char *sub = m->what[i] == SV_KEEP10 ? "The older ones go" : m->what[i] == SV_ALL ? "Every quick save of this game" : "The game goes on at this spot";
        dk_row(&k, b, &(dk_row_t){.label = m->lab[i], .sub = sub, .value = m->val[i], .pic = m->what[i] == SV_PLAY ? "play" : m->what[i] == SV_ALL ? "save" : "list"}, i == m->y, i == m->n - 1);
    }
    while ((g->n + cols - 1) / cols * p > 320 && cols < 40) { ++cols; p = 336.0f / (float)cols; }
    dk_tile(&k, (SDL_Rect){646, 76, 372, 372});
    for (int i = 0; i < g->n && i < cols * (int)(330 / p); ++i) {
        int quick = g->f[i].slot >= GST_QUICK, go = quick && (what == SV_ALL || (what == SV_KEEP10 && ++q > SAVES_KEEP));
        gone += go;
        gd_dots(&k, 664 + (int)((float)(i % cols) * p), 96 + (int)((float)(i / cols) * p), 1, 1, 0, 1, p, 0.76f, go ? th->danger_ink : th->text);
    }
    dk_tile(&k, (SDL_Rect){646, 460, 372, 238});
    int y = 484 + dk_text(&k, gone ? "Red goes, the rest stays" : "Nothing goes", 668, 484, 330, 22, 2, FONT_SEMIBOLD, th->text) + 10;
    dk_text(&k, "Slots 1 to 5, automatic and before reset always stay.", 668, y, 330, 20, 4, FONT_MEDIUM, th->muted);
}

/* ---- the page ---- */

void saves_dots_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = gd_kit(ctx, r);
    const save_set_t *s = saves_set();
    const saves_view_t *v = saves_view();
    gd_page(&k);
    games_cover_begin_frame();
    if (v->inside && v->page == SP_SAVES && saves_game()) { saves(&k, saves_game(), v->save); return; }
    dk_tabs(&k, (const char *const[]){"Save states", "BIOS files", "Systems", "Achievements"}, SP_COUNT, v->page);
    if (v->page == SP_BIOS) games_bios_all_dots(&k);
    else if (v->page == SP_SYSTEMS) games_sys_all_dots(&k);
    else if (v->page == SP_ACHV) achv_tab_dots(&k);
    else if (s->n > 0) games(&k, s, v);
    else if (!saves_ready()) dk_empty(&k, (SDL_Rect){6, 70, 1012, 628}, "search", "One moment", "Looking at the card\xE2\x80\xA6");
    else dk_empty(&k, (SDL_Rect){6, 70, 1012, 628}, "cart", "No save states", "Hold Menu and press Y in a game to make one.");
}
