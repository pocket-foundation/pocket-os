/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The photo wall: 4:3 cells filled by the picture, no plate and no caption, so
 * the screen is pictures (Console UI 3 across, Modern UI 5 across; geometry in
 * photos_priv.h). One line above the wall names the focused item and gives
 * its date and size, or what a folder holds. A folder is an album tile: its
 * first picture with the name on a band under it. A file that can't be shown
 * names itself on a plain tile. Rows glide (MO_SCROLL); focus is the kit's
 * ring around the cell, which glides in Console UI (MO_FOCUS). */
#include "domains/photos/photos_dots.h"
#include "core/empty_state.h"
#include "core/fsx.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/motion.h"
#include "core/sprite.h"
#include "core/types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *sep(void) { return ui_dots() ? ", " : " \xC2\xB7 "; }

/* "9 photos", "2 albums · 9 photos", "empty"; "" until the folder was looked at. */
void ph_album_facts(const ph_entry_t *e, char *out, size_t cap) {
    out[0] = '\0';
    if (!e->probed) return;
    char a[40] = "", p[40] = "";
    if (e->n_dirs > 0) snprintf(a, sizeof(a), "%d album%s", e->n_dirs, e->n_dirs == 1 ? "" : "s");
    if (e->n_photos > 0) snprintf(p, sizeof(p), "%d photo%s", e->n_photos, e->n_photos == 1 ? "" : "s");
    if (!a[0] && !p[0]) snprintf(out, cap, "%s", e->n_photos < 0 ? "" : "Empty");
    else snprintf(out, cap, "%s%s%s", a, a[0] && p[0] ? sep() : "", p);
}

void ph_photo_facts(const ph_entry_t *e, char *out, size_t cap) {
    static const char *const mon[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    char when[32] = "", sz[24], lsz[24];
    struct tm tmv;
    if (e->mtime > 0 && localtime_r(&e->mtime, &tmv))
        snprintf(when, sizeof(when), "%d %s %d%s", tmv.tm_mday % 100, mon[tmv.tm_mon % 12], (tmv.tm_year + 1900) % 10000, sep());
    str_size(sz, sizeof(sz), (long long)e->size);
    kb_copy(lsz, sizeof(lsz), sz);
    snprintf(out, cap, "%s%s%s%s", e->bad ? "Can't be shown" : "", e->bad ? sep() : "", when, lsz);
}

/* The line above the wall: the focused item's name, and what is known about it on the right. */
static void head_line(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const ph_entry_t *e) {
    int c = ui_console(), cy = TOPBAR_H + (c ? 30 : 26), np = c ? ui_m()->secondary_px : 18, fp = ui_meta_px();
    char facts[96];
    int days = ph_trash ? pht_days(ph_sel) : -1;
    if (days > 0) snprintf(facts, sizeof(facts), "Goes in %d day%s", days, days == 1 ? "" : "s");
    else if (ph_trash) snprintf(facts, sizeof(facts), "%s", days ? "" : "Goes soon");
    else if (e->is_dir) ph_album_facts(e, facts, sizeof(facts));
    else ph_photo_facts(e, facts, sizeof(facts));
    int fw = font_measure_tnum(f, facts, fp, FONT_MEDIUM);
    font_draw_ellipsis(f, r, e->name, 32, kb_ty(cy, np), SCREEN_W - 64 - fw - 28, np, FONT_SEMIBOLD, th->text);
    font_draw_tnum_right(f, r, facts, SCREEN_W - 32, kb_ty(cy, fp), fp, FONT_MEDIUM, th->muted);
}

/* foc: a photo grows over its neighbours above the focus bar (never a frame); an
 * album is a card, so its whole tile turns into the plate. */
static void draw_cell(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const ph_geo_t *G, int i, int x, int y, int foc) {
    const ph_entry_t *e = &ph_entries[i];
    int c = ui_console();
    SDL_Rect b = foc ? kb_pic_rect(x, y, G->cw, G->ch, G->gy) : (SDL_Rect){x, y, G->cw, G->ch};
    SDL_Texture *t = e->bad ? NULL : ph_thumb_get(i);
    if (!e->is_dir) {
        if (t && foc) {   /* one scaled copy for the focused photo */
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
            SDL_RenderCopy(r, t, NULL, &b);
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
            return;
        }
        if (t) { ph_thumb_draw(r, t, x, y, G->ch); return; }
        draw_rrect(r, b.x, b.y, b.w, b.h, G->rad, th->surface);
        if (!e->bad) return;   /* still coming: a quiet tile */
        int np = ui_meta_px();
        sprite_icon(r, ICON_INFO, 32, x + G->cw / 2, y + G->ch / 2 - np, th->muted);
        int nw = font_measure(f, e->name, np, FONT_MEDIUM), mw = G->cw - 28;
        if (nw > mw) nw = mw;
        font_draw_ellipsis(f, r, e->name, x + (G->cw - nw) / 2, kb_ty(y + G->ch / 2 + np + 8, np), mw, np, FONT_MEDIUM, th->muted);
        return;
    }
    int bh = c ? 60 : 40, np = c ? 22 : 16, ph = G->ch - bh;   /* album: picture, then the name band */
    draw_rrect(r, x, y, G->cw, G->ch, G->rad, kb_row_focused(foc) ? th->inv_fill : th->surface);
    if (t) ph_thumb_draw(r, t, x, y, ph);
    else sprite_icon(r, e->special ? ICON_CAM : ICON_FILES, 32, x + G->cw / 2, y + ph / 2 + 4, kb_row_muted(th, foc));
    int ix = x + (c ? 30 : 22), by = y + ph + bh / 2;
    sprite_icon(r, e->special ? ICON_CAM : ICON_FILES, 24, ix, by, kb_row_muted(th, foc));
    font_draw_ellipsis(f, r, e->name, ix + 22, kb_ty(by, np), x + G->cw - 14 - (ix + 22), np, FONT_SEMIBOLD, kb_row_fg(th, foc));
}

static void empty(app_ctx_t *ctx, SDL_Renderer *r) {
    int ret = shell_has_return(ctx), top = ph_at_root(), y = TOPBAR_H + 16;
    empty_state_t es = ph_trash
        ? (empty_state_t){PH_IMAGE, "Trash is empty", "Deleted photos wait here for 30 days.", NULL, "[B] Back"}
        : ph_pick
        ? (empty_state_t){PH_IMAGE, "No photos to choose from", "Copy JPEG, PNG, BMP or GIF files\nto the photos folder on SD1, then come back.", NULL,
                          top ? (ret ? "[B] Back" : "[B] Home") : "[B] Up"}
        : top
        ? (empty_state_t){PH_IMAGE, "No photos yet", "Copy JPEG, PNG, BMP or GIF files\nto the photos folder on SD1.",
                          "Open Files", ret ? "[A] Open Files  [B] Back" : "[A] Open Files  [B] Home"}
        : (empty_state_t){PH_IMAGE, "No photos here", "This folder has no pictures PocketOS can show.", NULL, "[B] Up"};
    empty_state_render(r, app_font(ctx), app_theme(ctx), 32, y, SCREEN_W - 64, KB_CONTENT_H - y - 8, &es);
}

void ph_grid_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { phd_wall(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    if (ph_count == 0) { empty(ctx, r); return; }
    if (ph_sheet) kb_focus_suppress(1);
    ph_geo_t G = ph_geo();
    int cols = G.cols, pitch = G.ch + G.gy, px = G.cw + G.gx;
    int row = ph_sel / cols;   /* the interface may have changed since the last move */
    if (row < ph_top_row) ph_top_row = row;
    if (row >= ph_top_row + G.rows) ph_top_row = row - G.rows + 1;
    head_line(r, f, th, &ph_entries[ph_sel]);

    static motion_t mo_scr, mo_fx, mo_fy;
    static unsigned key;
    int ts = ph_top_row * pitch, fx = (ph_sel % cols) * px, fy = row * pitch;
    if (key != ph_gen + (unsigned)cols) { key = ph_gen + (unsigned)cols; motion_set(&mo_scr, (float)ts); motion_set(&mo_fx, (float)fx); motion_set(&mo_fy, (float)fy); }
    if (abs(ts - (int)mo_scr.to) > pitch) motion_set(&mo_scr, (float)ts);   /* a page or letter jump lands at once */
    if (abs(fy - (int)mo_fy.to) > pitch || !ui_console()) { motion_set(&mo_fy, (float)fy); motion_set(&mo_fx, (float)fx); }
    int scr = motion_follow(&mo_scr, ts, MO_SCROLL);
    int ax = motion_follow(&mo_fx, fx, MO_FOCUS), ay = motion_follow(&mo_fy, fy, MO_FOCUS);
    /* the next row peeks in under the last full one: "more below" */
    SDL_Rect clip = {0, G.y - 14, SCREEN_W, KB_CONTENT_H - 4 - (G.y - 14)};
    SDL_RenderSetClipRect(r, &clip);
    int r0 = scr / pitch, r1 = (scr + clip.h) / pitch;
    for (int i = r0 * cols; i < ph_count && i < (r1 + 1) * cols; ++i)
        if (i != ph_sel || kb_focus_suppressed()) draw_cell(r, f, th, &G, i, G.x + (i % cols) * px, G.y + (i / cols) * pitch - scr, 0);
    if (!kb_focus_suppressed()) {   /* last, over its neighbours; the bar slides to it in console ui */
        draw_cell(r, f, th, &G, ph_sel, G.x + fx, G.y + fy - scr, 1);
        if (!ph_entries[ph_sel].is_dir) {
            SDL_Rect b = kb_pic_rect(G.x + ax, G.y + ay - scr, G.cw, G.ch, G.gy);
            kb_focus_bar(r, th, G.x + ax, b.y + b.h, G.cw);
        }
    }
    SDL_RenderSetClipRect(r, NULL);
    if (ph_sheet) { kb_focus_suppress(0); ph_wall_sheet(ctx, r); }
}
