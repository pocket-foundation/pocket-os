/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L   /* strcasecmp */
/* The albums wall of the music library: square covers with the album and its
 * artist under each, four across in console ui and five in modern ui. The
 * next row peeks in; rows glide (MO_SCROLL). Focus is the kit's cell focus
 * (kb_focus_cell), so the cover keeps its colours. An album without art shows
 * the flat stand-in tile; nothing is invented. Covers come from the album-art
 * cache (media_artwork.c): asked for only while the cell is on screen. */
#include "domains/media/media_browse_priv.h"
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "core/icons.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <string.h>
#include <strings.h>

typedef struct { int cols, cell_w, cell_h, gap, pad, cover, tpx, spx, x, y, h, rows; } wall_geo_t;

static void geo(wall_geo_t *g) {
    mb_layout_t L; mb_layout(&L);
    int con = ui_console();
    g->cols = con ? 4 : 5; g->gap = con ? 16 : 12; g->pad = con ? 12 : 8;
    g->cell_w = (960 - (g->cols - 1) * g->gap) / g->cols;
    g->cover = g->cell_w - 2 * g->pad;
    g->tpx = con ? ui_m()->secondary_px : 18; g->spx = con ? ui_m()->meta_px : 16;
    g->cell_h = g->pad + g->cover + (con ? 12 : 8) + g->tpx + 6 + g->spx + 4 + g->pad;
    g->x = L.x; g->y = L.y; g->h = L.bot - L.y;
    g->rows = ui_rows_fit(g->h, g->cell_h, g->gap);
    if (ui_dots()) g->cols = g->rows = 3;   /* media_dots_wall.c */
}

int mw_cols(void) { wall_geo_t g; geo(&g); return g.cols; }

/* The cursor moves over cells; *scroll is the first row in view. */
void mw_clamp(int *sel, int *scroll, int cnt) {
    wall_geo_t g; geo(&g);
    if (cnt <= 0) { *sel = 0; *scroll = 0; return; }
    if (*sel < 0) *sel = 0; else if (*sel >= cnt) *sel = cnt - 1;
    ui_scroll_follow(scroll, *sel / g.cols, g.rows, (cnt + g.cols - 1) / g.cols);
}

void mw_nav(input_action_t act, int *sel, int *scroll, int cnt) {
    wall_geo_t g; geo(&g);
    int s = *sel, last = cnt - 1, page = g.cols * g.rows;
    if (act == ACT_LEFT) { if (s > 0) s--; }
    else if (act == ACT_RIGHT) { if (s < last) s++; }
    else if (act == ACT_UP) { if (s >= g.cols) s -= g.cols; }
    else if (act == ACT_DOWN) { if (s + g.cols <= last) s += g.cols; else if (s / g.cols < last / g.cols) s = last; }
    else if (act == ACT_L2) s = s - page < 0 ? s % g.cols : s - page;
    else if (act == ACT_R2) s = s + page > last ? last : s + page;
    *sel = s;
    mw_clamp(sel, scroll, cnt);
}

/* The album that plays: same album and album artist as the playing library song. */
static int plays(const browse_group_t *gr) {
    int n = 0, li = media_session_lib_index();
    const music_track_t *tr = media_session_tracks(&n);
    if (li < 0 || li >= n || gr->first < 0 || gr->first >= n || !media_session_status()->title[0]) return 0;
    return strcasecmp(tr[li].album, tr[gr->first].album) == 0 &&
           strcasecmp(tr[li].albumartist, tr[gr->first].albumartist) == 0;
}

static motion_t g_scroll;
static unsigned g_key;
static int      g_init;

void mw_draw(app_ctx_t *ctx, SDL_Renderer *r, const browse_view_t *v, int dx) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    wall_geo_t g; geo(&g);
    int con = ui_console(), pitch = g.cell_h + g.gap, sel = *v->sel;
    unsigned key = (unsigned)v->tab + 1u;
    /* the last row rests on the bottom edge, so the row before it still shows above */
    int want = *v->scroll * pitch, most = (v->cnt + g.cols - 1) / g.cols * pitch - g.gap + 10 - g.h;
    if (want > most) want = most > 0 ? most : 0;
    if (!g_init || g_key != key) { motion_set(&g_scroll, (float)want); g_key = key; g_init = 1; }
    int sy = motion_follow(&g_scroll, want, MO_SCROLL);
    SDL_Rect old, clip = {0, g.y - 8, SCREEN_W, g.h + 8};   /* a little air above the first row */
    SDL_bool had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &old);
    if (had) SDL_IntersectRect(&old, &clip, &clip);
    SDL_RenderSetClipRect(r, &clip);
    int first = sy / pitch, lastrow = (sy + g.h) / pitch;
    for (int i = first * g.cols; i < v->cnt && i / g.cols <= lastrow; ++i) {
        const browse_group_t *gr = &v->groups[i];
        int x = g.x + dx + (i % g.cols) * (g.cell_w + g.gap), y = g.y + (i / g.cols) * pitch - sy;
        int foc = i == sel && !kb_focus_suppressed();
        SDL_Color mask = foc ? th->inv_fill : con ? mb_glass(th) : th->bg;
        if (foc) kb_focus_cell(r, th, x, y, g.cell_w, g.cell_h);
        if (con) { mask.a = 255; draw_rrect(r, x, y, g.cell_w, g.cell_h, 30, mask); }   /* opaque: the cover's corner mask matches it */
        int cx = x + g.pad, cy = y + g.pad;
        SDL_Texture *art = media_art_lib(r, gr->first, MEDIA_ART_MID);
        if (art) media_cover_tex(r, art, cx, cy, g.cover, mask);
        else {
            draw_rrect(r, cx, cy, g.cover, g.cover, 10, foc ? th->inv_fg : con ? th->surface_2 : th->track);
            sprite_icon(r, ICON_MUSIC, 32, cx + g.cover / 2, cy + g.cover / 2, th->muted);
        }
        if (plays(gr)) kb_play_marker(r, th, cx + g.cover - 32, cy + g.cover - 32);
        int ty = cy + g.cover + (con ? 12 : 8);
        font_draw_ellipsis(f, r, gr->name, cx, ty, g.cover, g.tpx, foc ? FONT_BOLD : FONT_SEMIBOLD, kb_row_fg(th, foc));
        font_draw_ellipsis(f, r, gr->sub, cx, ty + g.tpx + 6, g.cover, g.spx, FONT_REGULAR, kb_row_muted(th, foc));
    }
    if (had) SDL_RenderSetClipRect(r, &old); else SDL_RenderSetClipRect(r, NULL);
}
