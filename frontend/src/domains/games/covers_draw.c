/* SPDX-License-Identifier: AGPL-3.0-only */
/* Covers: the first page (the panel with the progress and the rows), and the
 * list and picture box its other pages use too. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/covers_priv.h"
#include "domains/games/covers_dots.h"
#include "core/ui.h"
#include "domains/games/games_cell.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_library.h"
#include "domains/games/games_ui.h"

#include <stdio.h>
#include <string.h>

/* ---- the newest cover ---- */

#define NEW_PX (ui_dots() ? 272 : 192)
static SDL_Texture *g_new;          /* our own copy: the picture cache is emptied while covers land */
static char         g_new_name[96], g_new_path[700], g_new_rel[384];
static Uint32       g_new_at;

/* Takes over the game found last, at most every 2 s: a picture that can be seen,
 * and no decoding all the time. */
static void newest(SDL_Renderer *r) {
    const art_status_t *st = art_job_status();
    Uint32 now = SDL_GetTicks();
    if (!st->last_rel[0]) { g_new_rel[0] = g_new_name[0] = g_new_path[0] = '\0'; return; }
    if (!g_new_path[0] && strcmp(g_new_rel, st->last_rel) != 0 && (!g_new_name[0] || now - g_new_at >= 2000u)) {
        snprintf(g_new_rel, sizeof(g_new_rel), "%s", st->last_rel);
        g_new_at = now;
        if (!cov_cover_path(st->last_folder, g_new_rel, g_new_path, sizeof(g_new_path))) g_new_path[0] = '\0';
    }
    if (!g_new_path[0]) return;
    SDL_Texture *t = games_cover_get_file(r, g_new_path);
    if (!t) { if (now - g_new_at > 4000u) g_new_path[0] = '\0'; return; }   /* not decoded yet, or it never will be */
    if (!g_new) g_new = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, NEW_PX, NEW_PX);
    if (g_new) {
        SDL_Texture *old = SDL_GetRenderTarget(r);
        int w = 0, h = 0;
        SDL_QueryTexture(t, NULL, NULL, &w, &h);
        SDL_SetTextureBlendMode(g_new, SDL_BLENDMODE_BLEND);
        SDL_SetRenderTarget(r, g_new);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
        SDL_RenderClear(r);
        int m = w > h ? w : h;
        if (m > 0) SDL_RenderCopy(r, t, NULL, &(SDL_Rect){(NEW_PX - w * NEW_PX / m) / 2, (NEW_PX - h * NEW_PX / m) / 2, w * NEW_PX / m, h * NEW_PX / m});
        SDL_SetRenderTarget(r, old);
        const char *b = strrchr(g_new_rel, '/');
        char stem[160];
        snprintf(stem, sizeof(stem), "%.159s", b ? b + 1 : g_new_rel);
        char *dot = strrchr(stem, '.');
        if (dot && dot != stem) *dot = '\0';
        art_clean_title(stem, g_new_name, sizeof(g_new_name));
    }
    g_new_path[0] = '\0';
}

SDL_Texture *cov_newest(SDL_Renderer *r, const char **name) {
    newest(r);
    *name = g_new_name;
    return g_new_name[0] ? g_new : NULL;
}

void cov_draw_shutdown(void) {
    cov_games_free();
    if (g_new) SDL_DestroyTexture(g_new);
    g_new = NULL;
    g_new_rel[0] = g_new_name[0] = g_new_path[0] = '\0';
}

static void newest_draw(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int cx, int y, int s, int np, int w, SDL_Color c) {
    if (!g_new || !g_new_name[0]) return;
    draw_rrect(r, cx - s / 2, y, s, s, s / 8, th->surface_2);
    SDL_RenderCopy(r, g_new, NULL, &(SDL_Rect){cx - s / 2 + 4, y + 4, s - 8, s - 8});
    int tw = font_measure(f, g_new_name, np, FONT_SEMIBOLD);
    if (tw > w) tw = w;
    font_draw_ellipsis(f, r, g_new_name, cx - tw / 2, kb_ty(y + s + 6 + np / 2, np), w, np, FONT_SEMIBOLD, c);
}

/* ---- shared ---- */

void cov_thumb(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int rad, const char *path, int con) {
    const theme_t *th = app_theme(ctx);
    if (!path || !path[0]) {
        const gcell_t box = {q.w, q.h, rad, 4, 0, 0};
        games_cell_sys(r, app_font(ctx), th, q.x, q.y, &box, con);
        return;
    }
    draw_rrect(r, q.x, q.y, q.w, q.h, rad, th->surface_2);
    SDL_Texture *t = games_cover_get_file(r, path);
    int w = 0, h = 0, in = rad / 3;
    if (!t || SDL_QueryTexture(t, NULL, NULL, &w, &h) != 0 || w <= 0 || h <= 0) return;
    int bw = q.w - 2 * in, bh = q.h - 2 * in, dw = bw, dh = h * bw / w;
    if (dh > bh) { dh = bh; dw = w * bh / h; }
    SDL_RenderCopy(r, t, NULL, &(SDL_Rect){q.x + (q.w - dw) / 2, q.y + (q.h - dh) / 2, dw, dh});
}

static int rows_fit(const cov_geo_t *g) { return ui_rows_fit(g->bot - g->top, g->h, g->gap); }

void cov_list(app_ctx_t *ctx, SDL_Renderer *r, cov_list_t *l, const cov_geo_t *g, int n, int sel, int first, cov_row_fn row) {
    const theme_t *th = app_theme(ctx);
    int vis = rows_fit(g), pitch = g->h + g->gap, foc = sel >= 0 && !kb_focus_suppressed();
    if (l->n != n) { l->scroll.init = 0; l->last = -1; l->n = n; }   /* another list */
    if (sel < 0) l->first = first;
    ui_scroll_follow(&l->first, sel < 0 ? l->first : sel, vis, n);
    if (sel < 0) l->last = -1;
    else if (gui_slide_hold(&l->slide, &l->scroll, &l->last, sel, 3)) motion_set(&l->scroll, (float)(l->first * pitch));
    int sc = motion_follow(&l->scroll, l->first * pitch, MO_SCROLL);
    SDL_Rect clip = {g->x - 12, g->top - 4, g->w + 24, vis * pitch - g->gap + 8};
    SDL_RenderSetClipRect(r, &clip);
    for (int pass = 0; pass < 2; ++pass) {   /* the plate slides between the faces and the words */
        for (int i = sc / pitch; i < n; ++i) {
            int y = g->top + i * pitch - sc;
            if (y >= clip.y + clip.h) break;
            if (pass) row(ctx, r, (SDL_Rect){g->x, y, g->w, g->h}, i, foc && i == sel);
            else kb_row(r, th, g->x, y, g->w, g->h, 0);
        }
        if (!pass && sel >= 0) kb_focus_slide(r, th, &l->slide, g->x, g->top + sel * pitch - sc, g->w, g->h);
    }
    SDL_RenderSetClipRect(r, NULL);
}

/* ---- the rows ---- */

static cov_row_t  g_rows[COV_ROWS];
static cov_list_t g_list;

static cov_geo_t geo(void) {
    if (!ui_console()) return (cov_geo_t){32, 960, 288, 702, 62, 6};
    return (cov_geo_t){378, 614, 152, ui_content_bot() - 8, ui_px(96), 10};
}

void cov_main_scroll(int d) {
    if (ui_dots()) { cov_dots_scroll(d); return; }
    int n = cov_rows(g_rows);
    cov_geo_t g = geo();
    int max = n - rows_fit(&g), to = g_list.first + d;
    if (max <= 0) return;
    g_cv.scroll = to < 0 ? 0 : to > max ? max : to;
}

/* An arrow into a tray (get), or one that points on (look). */
static void go_glyph(SDL_Renderer *r, int cx, int cy, int get, SDL_Color c) {
    if (!get) {
        draw_tri(r, (float)cx - 5, (float)cy - 11, (float)cx + 8, (float)cy, (float)cx - 5, (float)cy + 11, c);
        return;
    }
    draw_rect(r, cx - 13, cy + 9, 26, 4, c);
    draw_rect(r, cx - 13, cy + 3, 4, 8, c);
    draw_rect(r, cx + 9, cy + 3, 4, 8, c);
    draw_rect(r, cx - 2, cy - 13, 4, 11, c);
    draw_tri(r, (float)cx - 8, (float)cy - 4, (float)cx + 8, (float)cy - 4, (float)cx, (float)cy + 5, c);
}

static void main_row(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int i, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const cov_row_t *o = &g_rows[i];
    int con = ui_console(), cs = con ? (q.h - 20 < 76 ? q.h - 20 : 76) : 42, cw = con ? cs : 64, cy = q.y + q.h / 2, x = q.x + 10, rx = q.x + q.w - (con ? 24 : 20);
    if (o->kind == CR_GO || o->kind == CR_LOOK) {
        draw_rrect(r, x, cy - cs / 2, cw, cs, con ? 14 : 9, th->accent);
        go_glyph(r, x + cw / 2, cy, o->kind == CR_GO, th->accent_fg);
    } else if (o->kind == CR_GAME) cov_game_thumb(ctx, r, (SDL_Rect){x + (cw - cs) / 2, cy - cs / 2, cs, cs}, con ? 14 : 8, o->game);
    else cov_thumb(ctx, r, (SDL_Rect){x, cy - cs / 2, cw, cs}, con ? 14 : 8, NULL, o->con);
    int vp = con ? ui_px(22) : 19, tp = con ? ui_px(26) : 21, sp = con ? ui_px(20) : 17, tx = x + cw + 18;
    int vw = o->val[0] ? font_measure_tnum(f, o->val, vp, FONT_SEMIBOLD) : 0, end = rx - (vw ? vw + 20 : 0);
    int next = o->kind == CR_JOB && o->when == CW_NEXT;
    SDL_Color mu = kb_row_muted(th, foc), fg = next ? mu : kb_row_fg(th, foc), track = foc ? mu : th->track, bar = foc ? fg : th->text;
    if (vw) font_draw_tnum_right(f, r, o->val, rx, kb_ty(cy, vp), vp, FONT_SEMIBOLD, fg);
    if (con) {
        int two = o->bar >= 0 || o->sub[0], top = two ? q.y + q.h * 33 / 96 : cy;
        font_draw_ellipsis(f, r, o->label, tx, kb_ty(top, tp), end - tx, tp, FONT_SEMIBOLD, fg);
        if (o->bar >= 0) kb_bar(r, tx, q.y + q.h * 65 / 96, end - tx, 10, o->bar, track, bar);
        else if (o->sub[0]) font_draw_ellipsis(f, r, o->sub, tx, kb_ty(q.y + q.h * 67 / 96, sp), end - tx, sp, FONT_MEDIUM, mu);
        return;
    }
    end = rx - 170;   /* one column for the muted words */
    if (o->bar >= 0) { kb_bar(r, end - 320, cy - 4, 320, 8, o->bar, track, bar); end -= 320; }
    else if (o->sub[0]) {
        int sw = font_measure_tnum(f, o->sub, sp, FONT_MEDIUM);
        font_draw_tnum(f, r, o->sub, end - sw, kb_ty(cy, sp), sp, FONT_MEDIUM, mu);
        end -= sw;
    }
    font_draw_ellipsis(f, r, o->label, tx, kb_ty(cy, tp), end - 20 - tx, tp, FONT_SEMIBOLD, fg);
}

/* ---- the panel ---- */

static void panel_big(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const cov_panel_t *p, int pic) {
    const int x = 32, y = 152, w = 330, h = ui_content_bot() - 12 - y, in = 24, iw = w - 2 * in;
    int lp = ui_px(20), np = ui_px(46), rh = ui_px(30), lh = lp + 8, ty = y + 22;
    while (np > lp && font_measure_tnum(f, p->big, np, FONT_BOLD) > iw) --np;
    draw_rrect(r, x, y, w, h, 28, th->surface);
    font_draw_tnum(f, r, p->lab, x + in, kb_ty(ty + lp / 2, lp), lp, FONT_MEDIUM, th->muted);
    ty += lp + 10;
    font_draw_tnum(f, r, p->big, x + in, kb_ty(ty + ui_px(46) / 2, np), np, FONT_BOLD, th->text);
    ty += ui_px(46) + 8;
    if (p->sub[0]) font_draw_ellipsis(f, r, p->sub, x + in, kb_ty(ty + lp / 2, lp), iw, lp, FONT_MEDIUM, th->muted);
    ty += lp + 16;
    kb_bar(r, x + in, ty, iw, 12, p->p, th->track, th->text);
    ty += 12 + 14;
    int lines = p->note[0] ? gui_wrap(NULL, f, p->note, 0, 0, iw, lp, lh, 4, FONT_MEDIUM, th->text) : 0;
    int ny = y + h - 18 - lines * lh, fy = ny - (lines ? 12 : 0) - p->nf * rh;
    if (lines) gui_wrap(r, f, p->note, x + in, kb_ty(ny + lh / 2, lp), iw, lp, lh, 4, FONT_MEDIUM, th->text);
    for (int i = 0; i < p->nf; ++i) {
        int cy = fy + i * rh + rh / 2, vw = font_measure_tnum(f, p->f[i].v, lp, FONT_SEMIBOLD);
        font_draw_ellipsis(f, r, p->f[i].k, x + in, kb_ty(cy, lp), iw - vw - 10, lp, FONT_MEDIUM, th->muted);
        font_draw_tnum_right(f, r, p->f[i].v, x + w - in, kb_ty(cy, lp), lp, FONT_SEMIBOLD, th->text);
    }
    int s = fy - ty - lp - 18;   /* what is left in the middle */
    if (s > 120) s = 120;
    if (pic && s >= 64) newest_draw(r, f, th, x + w / 2, ty, s, lp, iw, th->text);
}

static void panel_mod(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const cov_panel_t *p, int pic) {
    const int x = 32, y = 134, w = 960, h = 142;
    int np = 34, show = pic && g_new && g_new_name[0];
    while (np > 20 && font_measure_tnum(f, p->big, np, FONT_BOLD) > 260) --np;
    draw_rrect(r, x, y, w, h, 14, th->surface);
    font_draw_tnum(f, r, p->lab, 54, kb_ty(157, 16), 16, FONT_MEDIUM, th->muted);
    font_draw_tnum(f, r, p->big, 54, kb_ty(191, np), np, FONT_BOLD, th->text);
    font_draw_ellipsis(f, r, p->sub, 54, kb_ty(225, 16), 260, 16, FONT_MEDIUM, th->muted);
    for (int i = 0; i < p->nf; ++i) {
        font_draw(f, r, p->f[i].k, 330 + i * 165, kb_ty(157, 16), 16, FONT_MEDIUM, th->muted);
        font_draw_tnum(f, r, p->f[i].v, 330 + i * 165, kb_ty(190, 21), 21, FONT_SEMIBOLD, th->text);
    }
    font_draw_ellipsis(f, r, p->note, 330, kb_ty(225, 17), show ? 490 : 640, 17, FONT_MEDIUM, th->text);
    kb_bar(r, 54, 250, show ? 760 : 916, 8, p->p, th->track, th->text);
    if (show) newest_draw(r, f, th, 906, 144, 96, 16, 150, th->muted);
}

void cov_main_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    cov_state_t cs = cov_state();
    int job = cs == CS_RUN || cs == CS_HOLD, n = cov_rows(g_rows), first = 0;
    cov_geo_t g = geo();
    cov_panel_t p;
    cov_panel(&p);
    if (cs == CS_RUN && !cov_one()) newest(r);
    if (ui_console()) panel_big(r, f, th, &p, cs == CS_RUN && !cov_one());
    else panel_mod(r, f, th, &p, cs == CS_RUN && !cov_one());
    if (g_cv.cur >= n) g_cv.cur = n > 0 ? n - 1 : 0;
    if (job) {   /* the row being worked on stays in view, one done one above it when there is room */
        int vis = rows_fit(&g);
        first = g_cv.scroll >= 0 ? g_cv.scroll : cov_now(g_rows, n) - vis + 2;
        if (first > n - vis) first = n - vis;
        if (first < 0) first = 0;
    }
    if (n == 0 && cov_one()) {
        int px = ui_console() ? ui_px(22) : 18;
        font_draw_center(f, r, cs == CS_DONE ? "Nothing new" : "The games show up here one by one", g.x + g.w / 2, kb_ty((g.top + g.bot) / 2, px), px, FONT_MEDIUM, th->muted);
        return;
    }
    cov_list(ctx, r, &g_list, &g, n, job ? -1 : g_cv.cur, first, main_row);
}
