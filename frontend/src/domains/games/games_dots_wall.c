/* SPDX-License-Identifier: AGPL-3.0-only */
/* A system's games as pictures or as a list, in the new look (games_dots.h): the systems in dots at the top, the tile about
 * the chosen game at the left, the letters at the right; a letter jump covers the games with that letter. */
#include "core/dots.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/launcher.h"
#include "core/motion.h"
#include "core/moves.h"
#include "core/ui.h"
#include "domains/games/games_browse.h"
#include "domains/games/games_dots.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_letters.h"
#include "domains/games/games_look.h"
#include "domains/games/games_pm_install.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_time.h"
#include "domains/games/games_view.h"

#include <stdio.h>
#include <string.h>

#define GX   326      /* the games, right of the tile */
#define GW   640
#define GY    74
#define GH   (DK_BOT - GY)

void gd_tags(const dk_t *k, int tab) {
    const char *v[WALL_TABS];
    int n = 0, at = -1;
    for (int i = 0; i < games_wall_tab_count(); ++i) {
        int con = games_wall_tab_con(i);
        if (con < 0 && con != WALL_TAB_FAV) continue;   /* tools: not walls, L1 / R1 pass them by */
        if (i == tab) at = n;
        v[n++] = con == WALL_TAB_FAV ? "*heart" : gd_tag(con);
    }
    dk_tags(k, v, n, at);
}

/* ---- pictures ---- */

typedef struct { int cols, cw, ch; } geo_t;

static geo_t geo(int tab) {
    int con = games_wall_tab_con(tab), ratio = con < 0 ? 100 : glook_ratio(con);
    geo_t g = {con < 0 ? 4 : ratio > 120 ? 3 : ratio < 90 ? 5 : 4, 0, 0};
    g.cw = GW / g.cols;
    g.ch = con < 0 ? 168 : g.cw * 100 / ratio + 4;
    if (g.ch > 210) g.ch = 210;
    return g;
}

int gd_wall_cols(int tab) { return geo(tab).cols; }

/* The name in the middle of q. */
static void named(const dk_t *k, SDL_Rect q, const char *name, const char *tail, SDL_Color c) {
    int px = ui_px(q.w * 12 / 100 < 17 ? 17 : q.w * 12 / 100 > 22 ? 22 : q.w * 12 / 100), lh = px * 118 / 100, w = q.w - 16, max = (q.h - 12) / lh;
    char t[128];
    while (px > 16 && kb_wrap(NULL, k->f, name, 0, 0, w, px, lh, max + 1, FONT_SEMIBOLD, c) > max) { --px; lh = px * 118 / 100; max = (q.h - 12) / lh; }
    gd_lines(k->f, name, tail, px, w, max, t, sizeof(t));
    for (const char *s = t; *s;) {   /* one long word, or a script without spaces: cut by letter, from the left */
        char word[128];
        size_t l = strcspn(s, " ");
        snprintf(word, sizeof(word), "%.*s", (int)l, s);
        if (font_measure(k->f, word, px, FONT_SEMIBOLD) > w) {
            int m = kb_wrap(NULL, k->f, t, 0, 0, w, px, lh, max, FONT_SEMIBOLD, c);
            kb_wrap(k->r, k->f, t, q.x + 8, q.y + (q.h - m * lh) / 2 + kb_ty(lh / 2, px), w, px, lh, max, FONT_SEMIBOLD, c);
            return;
        }
        for (s += l; *s == ' ';) ++s;
    }
    int n = 0, y;   /* centred line by line */
    char line[8][128];
    for (const char *s = t; *s && n < 8 && n < max;) {
        size_t fit = 0, i = 0;
        char *o = line[n++];
        while (s[i] && i < sizeof(line[0]) - 4) {
            do ++i; while (s[i] && s[i] != ' ');
            snprintf(o, sizeof(line[0]), "%.*s", (int)i, s);
            if (fit && font_measure(k->f, o, px, FONT_SEMIBOLD) > w) break;
            fit = i;
        }
        snprintf(o, sizeof(line[0]), "%.*s", n == max ? 120 : (int)fit, s);
        s += fit;
        while (*s == ' ') ++s;
    }
    y = q.y + (q.h - n * lh) / 2 + lh / 2;
    for (int i = 0; i < n; ++i, y += lh) {
        int tw = font_measure(k->f, line[i], px, FONT_SEMIBOLD);
        if (tw > w) tw = w;
        font_draw_ellipsis(k->f, k->r, line[i], q.x + (q.w - tw) / 2, kb_ty(y, px), tw + 1, px, FONT_SEMIBOLD, c);
    }
}

/* One game in its cell. The chosen one: its cover alone, larger, a bar under it. part: on its way to that, or back. */
static void cell(const dk_t *k, int x, int y, const geo_t *g, const wall_ref_t *refs, int n, int i, int foc, float part, int fav) {
    const game_rom_t *rom = games_wall_rom(&refs[i]);
    const SDL_Rect mat = {x + 3, y + 3, g->cw - 6, g->ch - 6}, big = {x + 2, y + 2, g->cw - 4, g->ch - 14}, in = {x + 11, y + 11, g->cw - 22, g->ch - 22};
    SDL_Rect at = foc ? big : in;
    char tail[40];
    int moves = part > 0 && part < 1;
    if (!foc || moves) draw_rrect(k->r, mat.x, mat.y, mat.w, mat.h, 14, k->th->surface);
    if (games_is_portmaster(rom->path)) {
        const SDL_Rect q = foc ? mat : in;
        if (foc) draw_rrect(k->r, q.x, q.y, q.w, q.h, 14, k->th->inv_fill);
        dots_pic(k->r, "port", q.x + q.w / 2, q.y + q.h * 38 / 100, 4.4f, foc ? k->th->inv_fg : k->th->text, DOTS_CENTER);
        font_draw_center(k->f, k->r, "PortMaster", q.x + q.w / 2, kb_ty(q.y + q.h * 78 / 100, ui_px(19)), ui_px(19), FONT_SEMIBOLD, foc ? k->th->inv_fg : k->th->text);
        return;
    }
    gd_state_t st = moves ? gd_cover_grow(k, rom, in, big, 12, k->th->surface, part, &at) : gd_cover(k, rom, at, 12, !foc, foc ? k->th->bg : k->th->surface, &at);
    if (st == GD_WAIT) {
        gd_size(k->r, rom, at.w, at.h, 0, &at.w, &at.h);
        if (foc) draw_rrect(k->r, x + (g->cw - at.w) / 2, y + (g->ch - 12 - at.h) / 2, at.w, at.h, 12, k->th->surface_2);
        return;
    }
    int up = 34;   /* the marks: beside the words, above them when there is no room */
    gd_tail(refs, n, i, tail, sizeof(tail));
    if (st == GD_NONE) {
        at = foc ? mat : in;
        if (foc) draw_rrect(k->r, at.x, at.y, at.w, at.h, 14, k->th->inv_fill);
        else draw_rrect(k->r, at.x, at.y, at.w, at.h, 10, k->th->surface_2);
        named(k, at, rom->title, tail, foc ? k->th->inv_fg : k->th->text);
    } else if (tail[0]) {   /* its neighbour's cover says the same */
        int px = 17, w = font_measure(k->f, tail, px, FONT_SEMIBOLD), max = at.w - 12;
        if (w > max - 20) w = max - 20;
        if (w + 20 > max - 32 * (games_has_spot(rom) + (rom->favorite && fav) + rom->finished)) up = 66;
        draw_rrect(k->r, at.x + 6, at.y + at.h - 34, w + 20, 28, 10, foc ? k->th->inv_fill : k->th->bg);
        font_draw_ellipsis(k->f, k->r, tail, at.x + 16, kb_ty(at.y + at.h - 20, px), w + 1, px, FONT_SEMIBOLD, foc ? k->th->inv_fg : k->th->text);
    }
    gd_marks_pic(k, rom, at.x + at.w - 6, at.y + at.h - up, foc && st == GD_COVER, fav, foc);
    if (moves) foc = 1;
    if (foc && st == GD_COVER) dk_bar(k, at.x + (int)((float)at.w * (1 - part) / 2), at.y + at.h + 4, (int)((float)at.w * part));   /* from its middle */
}

static void clip_on(const dk_t *k, SDL_Rect q, SDL_Rect *keep, int *had) {
    *had = SDL_RenderIsClipEnabled(k->r);
    SDL_RenderGetClipRect(k->r, keep);
    if (*had && !SDL_IntersectRect(&q, keep, &q)) q = (SDL_Rect){-1, -1, 1, 1};   /* only a part of the page is drawn */
    SDL_RenderSetClipRect(k->r, &q);
}

/* Where the rows of `pitch` stand: the chosen one keeps its neighbours, a jump lands at once. */
static int scroll(motion_t *m, int tab, int row, int rows, int fit, int pitch) {
    static int last_tab = -1, last_row, last_pitch;
    int top = row - (fit > 4 ? fit / 2 : 1);
    if (top > rows - fit) top = rows - fit;
    if (top < 0) top = 0;
    if (tab != last_tab || pitch != last_pitch || row - last_row > 2 || last_row - row > 2) motion_set(m, (float)(top * pitch));
    last_tab = tab; last_row = row; last_pitch = pitch;
    return motion_follow(m, top * pitch, MO_SCROLL);
}

static motion_t  g_mo;
static mv_flow_t g_grow = {.idea = MV_COVER};
static SDL_Rect  g_two[2];   /* the cells of the cover that shrinks and the one that grows */

/* While only those two change: the rest of the page stays as the frame before drew it. */
int gd_wall_damage(SDL_Rect *out) {
    if (!mv_on(&g_grow.m) || g_grow.from == g_grow.to || motion_running(&g_mo) || g_two[1].y + g_two[1].h > DK_BOT || g_two[0].y + g_two[0].h > DK_BOT) return 0;
    out[0] = g_two[0];
    out[1] = g_two[1];
    return 2;
}

static void pictures(const dk_t *k, int tab, const wall_ref_t *refs, int n, int sel) {
    const geo_t g = geo(tab);
    int sc = scroll(&g_mo, tab, sel / g.cols, (n + g.cols - 1) / g.cols, GH / g.ch, g.ch), had, foc = !kb_focus_suppressed(), fav = games_wall_tab_con(tab) != WALL_TAB_FAV;
    SDL_Rect keep;
    mv_flow_see(&g_grow, sel, mv_act(), 0);
    int was = g_grow.from;
    clip_on(k, (SDL_Rect){GX - 4, GY - 4, GW + 8, GH + 4}, &keep, &had);
    for (int i = sc / g.ch * g.cols; i < n; ++i) {
        int y = GY + i / g.cols * g.ch - sc;
        if (y >= DK_BOT) break;
        if (!mv_shows(k->r, (SDL_Rect){GX + i % g.cols * g.cw, y, g.cw, g.ch})) continue;
        if ((i != sel || !foc) && (i != was || mv_flow_part(&g_grow, i) <= 0)) cell(k, GX + i % g.cols * g.cw, y, &g, refs, n, i, 0, 0, fav);
    }
    for (int j = 0; j < 2; ++j) {   /* over its neighbours: the one before on its way back, then the chosen one */
        int i = j ? sel : was;
        g_two[j] = (SDL_Rect){GX + i % g.cols * g.cw, GY + i / g.cols * g.ch - sc, g.cw, g.ch};
        if (!mv_shows(k->r, g_two[j])) continue;
        float f = mv_flow_part(&g_grow, i);
        if (j ? foc : i != sel && i < n && f > 0) cell(k, GX + i % g.cols * g.cw, GY + i / g.cols * g.ch - sc, &g, refs, n, i, j, f, fav);
    }
    SDL_RenderSetClipRect(k->r, had ? &keep : NULL);
}

/* ---- list ---- */

#define ROW_GAP 3
static int row_h(void) { return ui_px(66); }
int gd_rows_page(void) { return (GH - 8 + ROW_GAP) / (row_h() + ROW_GAP); }

static void list_row(const dk_t *k, SDL_Rect q, const wall_ref_t *refs, int n, int i, int foc, int pics) {
    const game_rom_t *rom = games_wall_rom(&refs[i]);
    int cy = q.y + q.h / 2, ph = q.h - 14, pw = ph * 6 / 5, x = q.x + (pics ? 10 + pw + 18 : 18), rx = q.x + q.w - 18, vp = ui_px(18), px = ui_px(22);
    SDL_Color mu = kb_row_muted(k->th, foc);
    dk_plate(k, q, x, foc, i == n - 1);
    if (pics) {
        const SDL_Rect box = {q.x + 10, q.y + 7, pw, ph};
        if (games_is_portmaster(rom->path) || gd_cover(k, rom, box, 8, 0, kb_row_focused(foc) ? k->th->inv_fill : k->th->bg, NULL) != GD_COVER)
            draw_rrect(k->r, box.x, box.y, box.w, box.h, 8, kb_row_focused(foc) ? DOTS_FOC_OFF : k->th->surface_2);
    }
    char v[24], tail[40], t[128];
    games_time_text(gd_secs(rom), v, sizeof(v));
    if (v[0]) rx -= font_draw_right(k->f, k->r, v, rx, kb_ty(cy, vp), vp, FONT_MONO, mu) + 14;
    rx = gd_marks_row(k, rom, rx, cy, mu) - 6;
    gd_tail(refs, n, i, tail, sizeof(tail));
    gd_line(k->f, rom->title, tail, px, FONT_SEMIBOLD, rx - x, t, sizeof(t));
    font_draw_ellipsis(k->f, k->r, t, x, kb_ty(cy, px), rx - x + 1, px, FONT_SEMIBOLD, kb_row_fg(k->th, foc));
}

static void list(const dk_t *k, int tab, const wall_ref_t *refs, int n, int sel) {
    int h = row_h(), step = h + ROW_GAP, sc = scroll(&g_mo, tab, sel, n, gd_rows_page(), step), had, pics = games_view_pics(games_wall_tab_con(tab));
    SDL_Rect keep;
    clip_on(k, (SDL_Rect){GX - 4, GY - 2, GW + 8, GH - 4}, &keep, &had);
    for (int i = sc / step; i < n; ++i) {
        int y = GY + i * step - sc;
        if (y >= DK_BOT - 6) break;
        list_row(k, (SDL_Rect){GX, y, GW, h}, refs, n, i, i == sel && !kb_focus_suppressed(), pics);
    }
    SDL_RenderSetClipRect(k->r, had ? &keep : NULL);
}

/* ---- nothing there ---- */

static void empty(app_ctx_t *ctx, const dk_t *k, int con) {
    const SDL_Rect all = {6, 68, 1012, 630};
    char s[200];
    if (con == WALL_TAB_REC) { dk_head(k, "Recents", NULL); dk_empty(k, (SDL_Rect){6, 74, 1012, 624}, "reel", "Nothing played yet", "The games you play wait here, newest first, with a picture of the spot where you left them."); return; }
    if (con == WALL_TAB_FAV) { dk_empty(k, all, "heart", "No favorites yet", ui_ab("Press X on a game to keep it here.")); return; }
    if (con == games_ports_con()) {
        if (pm_install_running() || games_ports_failed()) { games_ports_render_panel(ctx, k->r, all.x, all.y, all.w, all.h); return; }
        static const char *said;
        const char *t = games_ports_pm_installed() ? "No ports yet" : "Get PortMaster";
        if (t != said) fprintf(stderr, "[ports] page: %s\n", said = t);   /* the log, and scripts/test-ports.sh */
        snprintf(s, sizeof(s), "%s%s", games_ports_pm_installed() ? "Open PortMaster to get free games. It needs Wi-Fi." : "PortMaster brings free games made for handhelds. It needs Wi-Fi once, 25 MB.",
                 launcher_port_display_ready() ? "" : " This build has no graphics driver for ports, so they can't start.");
        dk_empty(k, all, "parcel", "No ports yet", s);
        return;
    }
    snprintf(s, sizeof(s), "%s is ready. Copy games to SD1/roms/%s, then press Y and pick Refresh.", games_wall_label(con), con < 0 ? "" : games_lib_console(con)->folder);
    dk_empty(k, all, "cart", "No games for it yet", s);
}

/* ---- a frame ---- */

static void page(app_ctx_t *ctx, SDL_Renderer *r, int tab, const wall_ref_t *refs, int n, int sel, int rest) {
    const dk_t k = {r, app_font(ctx), app_theme(ctx)};
    int con = games_wall_tab_con(tab), cur;
    games_view_t v = games_view_of(con);
    if (n <= 0 || (v == GV_PORTS && games_ports_panel_wanted(n))) { empty(ctx, &k, con); return; }
    if (v == GV_BIG) {
        gd_big_render(&k, tab, refs, n, sel, rest);
        if (games_letters_shown()) gd_jump(&k, (SDL_Rect){6, 74, 1012, 624}, refs, n, sel);
    } else {
        char tail[40];
        gd_tail(refs, n, sel, tail, sizeof(tail));
        if (mv_shows(r, (SDL_Rect){0, 0, GX - 4, DK_BOT})) gd_side(&k, games_wall_rom(&refs[sel]), tail, con < 0, rest);
        if (games_letters_shown()) gd_jump(&k, (SDL_Rect){GX, 70, GW + 6, 628}, refs, n, sel);
        else if (v == GV_LIST) list(&k, tab, refs, n, sel);
        else pictures(&k, tab, refs, n, sel);
        const gd_letters_t *l = gd_letters(refs, n, sel, &cur);
        dk_rail(&k, l->name, l->n, cur, 78, 692);
    }
}

/* L1 and R1: the next system comes in from its side. */
static int aside(int tab) {
    static mv_t m;
    static int at, way;
    static unsigned seen;
    unsigned now = motion_frames();
    if (seen != now) {
        int next = seen == now - 1 && mv_pressed() && (mv_act() == ACT_L1 || mv_act() == ACT_R1);
        if (tab != at || seen != now - 1) m.dur = 0;
        if (tab != at && next) { way = mv_act() == ACT_L1 ? -1 : 1; mv_start(&m, MV_SIDE, 150, 0); }
        at = tab;
        seen = now;
    }
    return mv_on(&m) ? way * (int)(28 * (1 - motion_ease(mv_at(&m))) + 0.5f) : 0;
}

void gd_wall_render(app_ctx_t *ctx, SDL_Renderer *r, int tab, const wall_ref_t *refs, int n, int sel, int rest) {
    const dk_t k = {r, app_font(ctx), app_theme(ctx)};
    int dx = aside(tab);
    if (tab != WALL_TAB_ALONE) gd_tags(&k, tab);
    if (dx) SDL_RenderSetViewport(r, &(SDL_Rect){dx, 0, SCREEN_W, SCREEN_H});
    page(ctx, r, tab, refs, n, sel, rest);
    if (dx) SDL_RenderSetViewport(r, NULL);
}
