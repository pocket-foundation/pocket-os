/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files rendering, Console UI ("Roomy", docs/pocketos-v4-large-mock.html
 * "files"): 100 px rows with an icon tile, the name and a sub-label in words,
 * inverse-fill focus that slides (MO_FOCUS) and a list that scrolls by rows
 * (MO_SCROLL). Same state and input as Modern UI (files_view.c). */
#include "domains/files/files_priv.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/sprite.h"
#include "core/types.h"
#include "core/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MX 32
#define ROW_W (SCREEN_W - 2 * MX)

static motion_t g_mo_foc, g_mo_scr, g_mo_root;
static char g_mo_key[MAX_P + 8];

int fs_kind_icon(fkind_t k) {
    static const int ic[] = {ICON_FILES, ICON_MUSIC, ICON_VIDEO, ICON_READER,
                             ICON_PHOTOS, ICON_GAMES, ICON_LIST, ICON_INFO};
    return (k >= 0 && k <= KIND_OTHER) ? ic[k] : ICON_INFO;
}

void fs_tile(SDL_Renderer *r, const theme_t *th, int x, int cy, int icon, int foc, SDL_Color ink) {
    const ui_metrics_t *m = ui_m();
    int t = m->icon_tile, inv = kb_row_focused(foc);
    draw_rrect(r, x, cy - t / 2, t, t, 16, inv ? th->inv_fg : th->surface_2);
    sprite_icon(r, icon, m->icon_px, x + t / 2, cy, inv ? th->inv_fill : ink);
}

/* Check mark as two thick strokes (anti-aliased triangles). */
static void stroke(SDL_Renderer *r, float x0, float y0, float x1, float y1, float t, SDL_Color c) {
    float dx = x1 - x0, dy = y1 - y0, len = SDL_sqrtf(dx * dx + dy * dy);
    if (len <= 0.0f) return;
    float nx = -dy / len * t / 2, ny = dx / len * t / 2;
    draw_tri(r, x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, c);
    draw_tri(r, x0 + nx, y0 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
}

static void check_box(SDL_Renderer *r, const theme_t *th, int x, int cy, int on, int foc) {
    int s = 40;
    if (!on) {
        draw_rrect(r, x, cy - s / 2, s, s, 12, kb_row_focused(foc) ? th->inv_muted : th->control);
        draw_rrect(r, x + 4, cy - s / 2 + 4, s - 8, s - 8, 9, kb_row_focused(foc) ? th->inv_fill : th->surface);
        return;
    }
    draw_rrect(r, x, cy - s / 2, s, s, 12, th->accent);
    float cx = x + s / 2.0f;
    stroke(r, cx - 10, cy + 1, cx - 3, cy + 8, 4.5f, th->accent_fg);
    stroke(r, cx - 3, cy + 8, cx + 11, cy - 7, 4.5f, th->accent_fg);
}

/* Rows that fit under the crumb (and banner) in Console UI. */
static int list_top(void) { return TOPBAR_H + 8 + 48 + 10; }
static int banner_on(void) { return fs_marking() || fs_clip_mode != CLIP_NONE; }
int fs_c_page_rows(void) {
    int y = list_top() + (banner_on() ? 56 + 10 : 0);
    return ui_rows_fit(KB_CONTENT_H - 6 - y, 82, 10);
}

void fs_c_render_roots(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int ncard;
    const fs_card_t *card = fs_cards(&ncard);
    int rh = m->row_h + ui_px(40), gap = m->row_gap + 4, y0 = KB_TABS_Y + m->tabs_h + 16;
    int fy = motion_follow(&g_mo_root, y0 + fs_root_sel * (rh + gap), MO_FOCUS);
    kb_focus_row(r, th, MX, fy, ROW_W, rh);
    int tx = MX + m->row_pad + m->icon_tile + 20, tw = MX + ROW_W - m->row_pad - tx;
    for (int i = 0; i < ncard; ++i) {
        int y = y0 + i * (rh + gap), foc = (i == fs_root_sel), inv = kb_row_focused(foc);
        if (!foc || kb_focus_suppressed()) draw_rrect(r, MX, y, ROW_W, rh, 22, th->surface);
        SDL_Color fg = card[i].have ? kb_row_fg(th, foc) : kb_row_muted(th, foc), mu = kb_row_muted(th, foc);
        fs_tile(r, th, MX + m->row_pad, y + rh / 2, ICON_SD, foc, fg);
        int l1 = y + rh * 30 / 100;
        font_draw(f, r, card[i].name, tx, kb_ty(l1, m->primary_px), m->primary_px, FONT_SEMIBOLD, fg);
        int nw = font_measure(f, card[i].name, m->primary_px, FONT_SEMIBOLD) + 16;
        font_draw(f, r, card[i].role, tx + nw, kb_ty(l1, m->secondary_px), m->secondary_px, FONT_MEDIUM, mu);
        font_draw_tnum_right(f, r, card[i].space, tx + tw, kb_ty(l1, m->secondary_px), m->secondary_px, FONT_MEDIUM,
                             card[i].low && !inv ? th->danger_ink : mu);
        if (card[i].have) {
            int by = y + rh * 78 / 100, fw = tw * card[i].pct / 100;
            draw_rrect(r, tx, by, tw, 10, 5, inv ? th->inv_muted : th->surface_2);
            if (fw < 10) fw = 10;
            draw_rrect(r, tx, by, fw, 10, 5, card[i].low ? th->danger : inv ? th->inv_fg : th->text);
        }
    }
    for (int t = 0; t < fs_trash_rows(); ++t) {   /* a card's trash, while it holds something */
        int i = ncard + t, y = y0 + i * (rh + gap), foc = (i == fs_root_sel);
        if (!foc || kb_focus_suppressed()) draw_rrect(r, MX, y, ROW_W, rh, 22, th->surface);
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        char sub[48]; fs_trash_row_text(t, sub, sizeof(sub));
        fs_tile(r, th, MX + m->row_pad, y + rh / 2, ICON_TRASH, foc, fg);
        font_draw(f, r, "Trash", tx, kb_ty(y + rh / 2, m->primary_px), m->primary_px, FONT_SEMIBOLD, fg);
        font_draw_tnum_right(f, r, sub, tx + tw, kb_ty(y + rh / 2, m->secondary_px), m->secondary_px, FONT_MEDIUM, mu);
    }
}

static void crumb(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int y = TOPBAR_H + 8, cy = y + 24;
    char dn[32]; fs_drive_label(dn, sizeof(dn));
    int cw = font_measure(f, dn, m->secondary_px, FONT_SEMIBOLD) + 76;
    draw_rrect(r, MX, y, cw, 48, 16, th->track);
    sprite_icon(r, fs_remote ? ICON_GLOBE : ICON_SD, 28, MX + 32, cy, th->text);
    font_draw(f, r, dn, MX + 56, kb_ty(cy, m->secondary_px), m->secondary_px, FONT_SEMIBOLD, th->text);
    char meta[64];
    fs_count_label(meta, sizeof(meta));
    int mw = font_measure_tnum(f, meta, m->meta_px, FONT_MEDIUM);
    font_draw_tnum_right(f, r, meta, SCREEN_W - MX, kb_ty(cy, m->meta_px), m->meta_px, FONT_MEDIUM, fs_sel_count() > 0 ? th->text : th->muted);
    font_draw_ellipsis(f, r, fs_crumb_path(), MX + cw + 18, kb_ty(cy, m->secondary_px),
                       SCREEN_W - MX - mw - 24 - (MX + cw + 18), m->secondary_px, FONT_MEDIUM, th->muted);
}

static void banner(app_ctx_t *ctx, SDL_Renderer *r, int y) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    char cb[360];
    const char *right;
    if (!fs_banner(cb, sizeof(cb), &right)) return;
    int cy = y + 28;
    draw_rrect(r, MX, y, ROW_W, 56, 18, th->track);
    if (right) {
        font_draw_tnum(f, r, cb, MX + 24, kb_ty(cy, m->secondary_px), m->secondary_px, FONT_SEMIBOLD, th->text);
        font_draw_right(f, r, right, MX + ROW_W - 24, kb_ty(cy, m->meta_px), m->meta_px, FONT_MEDIUM, th->muted);
    } else font_draw_ellipsis(f, r, cb, MX + 24, kb_ty(cy, m->meta_px), ROW_W - 48, m->meta_px, FONT_MEDIUM, th->text);
}

/* "gba · 4.1 mb", "Playing"; folders have none (the tile says it) */
static void sub_label(const f_entry_t *e, int playing, char *o, size_t c) {
    if (!strcmp(e->name, "..")) { snprintf(o, c, "Up one folder"); return; }
    if (playing) { snprintf(o, c, "Playing"); return; }
    if (e->is_dir) { o[0] = '\0'; return; }
    char tag[16], sz[32];
    kb_copy(tag, sizeof(tag), fs_ktag(e));
    fs_fsize(sz, sizeof(sz), e->size, 0);
    snprintf(o, c, "%s \xC2\xB7 %s%s", tag, sz, e->writable || !e->statd ? "" : " \xC2\xB7 read only");
}

void fs_c_render_browse(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    crumb(ctx, r);
    int y = list_top();
    if (banner_on()) { banner(ctx, r, y); y += 56 + 10; }
    if (fs_count == 0) { fs_empty_render(ctx, r, MX, y, ROW_W); return; }
    int vis = fs_c_page_rows(), rh = 82, rgap = 10, pitch = rh + rgap;
    int start = fs_first_row(vis);
    /* a new folder or a page jump moves at once; single steps glide */
    char key[MAX_P + 8]; snprintf(key, sizeof(key), "%d:%s", banner_on(), fs_cwd);
    int fresh = strcmp(key, g_mo_key) != 0;
    if (fresh) { snprintf(g_mo_key, sizeof(g_mo_key), "%s", key); }
    int ts = start * pitch, tf = fs_sel * pitch;
    if (fresh || abs(ts - (int)g_mo_scr.to) > pitch) motion_set(&g_mo_scr, (float)ts);
    if (fresh || abs(tf - (int)g_mo_foc.to) > pitch) motion_set(&g_mo_foc, (float)tf);
    int scr = motion_follow(&g_mo_scr, ts, MO_SCROLL), fy = motion_follow(&g_mo_foc, tf, MO_FOCUS);
    int list_h = vis * pitch - rgap;
    SDL_Rect clip = {0, y, SCREEN_W, list_h};
    SDL_RenderSetClipRect(r, &clip);
    int first = scr / pitch, last = (scr + list_h) / pitch;
    for (int i = first; i <= last && i < fs_count; ++i) {
        int ry = y + i * pitch - scr;
        if (i != fs_sel || kb_focus_suppressed()) draw_rrect(r, MX, ry, ROW_W, rh, 22, th->surface);
    }
    kb_focus_row(r, th, MX, y + fy - scr, ROW_W, rh);
    int marking = fs_marking();
    int tile_x = MX + m->row_pad + (marking ? 56 : 0), tx = tile_x + m->icon_tile + 20;
    for (int i = first; i <= last && i < fs_count; ++i) {
        fs_entry_ensure(i);   /* lazy stat: only rows on screen */
        const f_entry_t *e = &fs_entries[i];
        int ry = y + i * pitch - scr, cy = ry + rh / 2, foc = (i == fs_sel), playing = fs_is_playing(e);
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        if (marking && strcmp(e->name, "..") != 0) check_box(r, th, MX + m->row_pad, cy, e->selected, foc);
        if (playing) {
            int t = m->icon_tile;
            draw_rrect(r, tile_x, cy - t / 2, t, t, 16, th->play);
            sprite_glyph(r, GLYPH_PLAY, m->icon_px, tile_x + t / 2, cy, th->play_fg);
        } else fs_tile(r, th, tile_x, cy, fs_kind_icon(e->kind), foc, th->text);
        char sub[96]; sub_label(e, playing, sub, sizeof(sub));
        int tw = MX + ROW_W - m->row_pad - tx;
        font_draw_ellipsis(f, r, e->name, tx, kb_ty(sub[0] ? cy - rh * 15 / 100 : cy, m->primary_px), tw, m->primary_px, FONT_SEMIBOLD, fg);
        if (sub[0]) font_draw_ellipsis(f, r, sub, tx, kb_ty(cy + rh * 17 / 100, m->secondary_px), tw, m->secondary_px, FONT_MEDIUM,
                           playing && !kb_row_focused(foc) ? th->accent_ink : mu);
    }
    SDL_RenderSetClipRect(r, NULL);
}
