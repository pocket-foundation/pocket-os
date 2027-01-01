/* SPDX-License-Identifier: AGPL-3.0-only */
/* Playlist overlay panels (media_pl.h), in the style of the music options
 * sheet (media_sheets_draw.c): veil + panel with a 2 px control edge, a title
 * row, icon-tile rows (Console: Roomy rows with inverse focus; Modern: Keybed
 * 64 px rows). Destructive rows (remove, delete) are red; the confirmation is
 * cancel (green) first, then the red action. */
#include "domains/media/media_pl.h"
#include "domains/media/media_session.h"
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "core/icons.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>

static const char *act_label(int a) {
    static const char *const l[] = {"Add to playlist\xE2\x80\xA6", "Favorite", "Move", "Remove from playlist",
                                    "Play", "Shuffle", "Rename", "Delete playlist", "Play next", "Add to queue", "Rescan library"};
    return (a >= 0 && a <= PLA_RESCAN) ? l[a] : "";
}

static int act_icon(int a) {
    switch (a) {
    case PLA_ADD:     return ICON_PLUS;
    case PLA_LIKE:    return ICON_STAR;
    case PLA_MOVE:    return ICON_BARS;
    case PLA_SHUFFLE: return ICON_SHUFFLE;
    case PLA_RENAME:  return ICON_FILES;
    case PLA_QUEUE:   return ICON_LIST;
    case PLA_RESCAN:  return ICON_REPEAT;
    default:          return ICON_TRASH;
    }
}

/* Icon tile at the row's left; play gets the play glyph, destructive rows a red tile. */
static int tile(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int icon, int glyph, int danger, int x, int cy, int foc) {
    const ui_metrics_t *m = ui_m();
    int con = m->console, ts = con ? m->icon_tile : 40, ip = con ? m->icon_px : 24, rad = con ? 16 : 10;
    int inv = kb_row_focused(foc);
    SDL_Color bg = danger ? th->danger : inv ? th->inv_fg : th->surface_2;
    SDL_Color fg = danger ? th->danger_fg : inv ? th->inv_fill : th->text;
    draw_rrect(r, x, cy - ts / 2, ts, ts, rad, bg);
    float cx = (float)(x + ts / 2), c = (float)cy, a = (float)ip / 4;
    if (glyph == PLA_PLAY || glyph == PLA_NEXT) sprite_glyph(r, glyph == PLA_PLAY ? GLYPH_PLAY : GLYPH_NEXT, ip, x + ts / 2, cy, fg);
    else if (glyph == PLA_MOVE) {   /* up / down: carry the song */
        draw_tri(r, cx - a, c - 3, cx + a, c - 3, cx, c - 3 - a * 1.2f, fg);
        draw_tri(r, cx - a, c + 3, cx + a, c + 3, cx, c + 3 + a * 1.2f, fg);
    } else if (glyph == PLA_RENAME) font_draw_center(f, r, "Aa", x + ts / 2, kb_ty(cy, ip * 3 / 4), ip * 3 / 4, FONT_SEMIBOLD, fg);
    else sprite_icon(r, icon, ip, x + ts / 2, cy, fg);
    return x + ts + (con ? 20 : 16);
}

static void row(app_ctx_t *ctx, SDL_Renderer *r, int i, int x, int y, int w, int h, int foc, void *u) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    const pl_view_t *v = u;
    int con = m->console, lp = ui_label_px(), vp = ui_value_px();
    int inv = kb_row_focused(foc), cy = y + h / 2, right = x + w - 16;
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    const char *label;
    char val[48] = "";
    int chevron = 0, danger = 0, tx;
    if (v->kind == PLS_PICK) {
        label = i == 0 ? "New playlist\xE2\x80\xA6" : media_playlist_name(i - 1);
        tx = tile(r, f, th, i == 0 ? ICON_PLUS : ICON_LIST, -1, 0, x + 16, cy, foc);
        if (i > 0 && media_playlist_has(i - 1, v->single)) snprintf(val, sizeof(val), "Added");
        else if (i > 0) {
            int n = 0;
            media_playlist_tracks(i - 1, &n);
            snprintf(val, sizeof(val), "%d %s", n, n == 1 ? "song" : "songs");
        } else chevron = 1;
    } else {
        int a = v->acts[i];
        label = act_label(a);
        danger = a == PLA_REMOVE || a == PLA_DELETE;
        chevron = a == PLA_ADD || a == PLA_RENAME;
        tx = tile(r, f, th, act_icon(a), a, danger, x + 16, cy, foc);
        if (a == PLA_LIKE) {
            int tw = kb_toggle_w();
            kb_toggle(r, th, right - 30 - tw, cy - kb_toggle_h() / 2, v->liked);
            right -= tw + 20;
        }
    }
    if (chevron) icon_chevron_right(r, right - 6, cy, con ? 14 : 12, mu);
    right -= 30;
    if (val[0]) {
        SDL_Color vc = val[0] == 'A' ? (inv ? th->inv_fg : th->accent_ink) : mu;
        right -= font_draw_tnum_right(f, r, val, right, kb_ty(cy, vp), vp, FONT_MEDIUM, vc) + 20;
    }
    font_draw_ellipsis(f, r, label, tx, kb_ty(cy, lp), right - tx, lp, FONT_SEMIBOLD, danger && !inv ? th->danger_ink : fg);
}

static void draw_confirm(app_ctx_t *ctx, SDL_Renderer *r, const pl_view_t *v) {
    int w = ui_console() ? 820 : 640, h = ui_console() ? 400 : 290;
    SDL_Rect box = {ui_centre_x(w), (KB_CONTENT_H - h) / 2, w, h};
    kb_confirm(r, app_font(ctx), app_theme(ctx), box, v->title, v->body, v->act, v->confirm - 1);
}

void media_pl_draw(app_ctx_t *ctx, SDL_Renderer *r, const pl_view_t *v) {
    static kb_sheet_t mo;   /* rise on open */
    int dy = kb_sheet_dy(&mo, 1);
    if (ui_dots()) { md_pl(ctx, r, v); return; }
    if (v->kind == PLS_CONFIRM) { draw_confirm(ctx, r, v); return; }
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int con = m->console, rh = con ? m->sheet_row_h : 64, gap = con ? 8 : 0, w = con ? 760 : 640;
    int top_y = TOPBAR_H + 24, avail = KB_CONTENT_H - 24 - top_y, n = v->n;
    int vis = ui_rows_fit(avail - media_sheet_title_h() - 16, rh, gap);
    if (vis > n) vis = n;
    static int top;
    if (v->sel < top) top = v->sel;
    if (v->sel >= top + vis) top = v->sel - vis + 1;
    if (top > n - vis) top = n - vis;
    if (top < 0) top = 0;
    int lh = vis * (rh + gap) - gap, h = media_sheet_title_h() + lh + 16, x = (SCREEN_W - w) / 2, y = top_y + (avail - h) / 2 + dy;
    kb_panel(r, th, x, y, w, h);
    media_sheet_title(r, f, th, x, y, w, v->title, v->meta);
    static media_list_mo_t lmo;
    media_list_t l = {x + 12, y + media_sheet_title_h(), w - 24, lh, rh, gap, n, v->sel, top, con, 0x50u + (unsigned)v->kind};
    media_list_draw(ctx, r, &lmo, &l, row, (void *)v);
}
