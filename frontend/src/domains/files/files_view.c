/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files rendering, Keybed style: flat 60 px rows (no card chrome), tonal
 * storage rows with a kb_progress bar, key-based overlay panels. */
#include "domains/files/files_dots.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/tabbar.h"
#include "core/types.h"
#include "core/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MX 32
#define ROW_W (SCREEN_W - 2 * MX)
#define ROW_H 60


static void draw_check(SDL_Renderer *r, int cx, int cy, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    for (int t = -1; t <= 1; ++t) {
        SDL_RenderDrawLine(r, cx - 6, cy + t, cx - 2, cy + 4 + t);
        SDL_RenderDrawLine(r, cx - 2, cy + 4 + t, cx + 6, cy - 5 + t);
    }
}

static void render_roots(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    int y = 142, ncard;
    const fs_card_t *card = fs_cards(&ncard);
    for (int i = 0; i < ncard; ++i, y += 112) {
        int have = card[i].have, pct = card[i].pct, low = card[i].low;
        int foc = i == fs_root_sel;
        if (foc) kb_focus_row(r, th, MX, y, ROW_W, 100);
        SDL_Color ink = have ? kb_row_fg(th, foc) : kb_row_muted(th, foc);
        sprite_icon(r, ICON_SD, 32, MX + 44, y + 34, ink);
        font_draw(f, r, card[i].name, MX + 84, kb_ty(y + 30, 24), 24, FONT_SEMIBOLD, ink);
        font_draw(f, r, card[i].role, MX + 84 + font_measure(f, card[i].name, 24, FONT_SEMIBOLD) + 14,
                  kb_ty(y + 30, 18), 18, FONT_REGULAR, kb_row_muted(th, foc));
        font_draw_tnum_right(f, r, card[i].space, MX + ROW_W - 24, kb_ty(y + 30, 18), 18, low ? FONT_BOLD : FONT_MEDIUM,
                             low && !kb_row_focused(foc) ? th->danger_ink : kb_row_muted(th, foc));
        if (have) {   /* no mount path under the name: the card is "sd1" everywhere in Files */
            if (low) { draw_rrect(r, MX + 84, y + 76, ROW_W - 124, 10, 5, th->track);
                       draw_rrect(r, MX + 84, y + 76, (ROW_W - 124) * pct / 100 > 10 ? (ROW_W - 124) * pct / 100 : 10, 10, 5, th->danger); }
            else kb_progress(r, th, MX + 84, y + 76, ROW_W - 124, pct / 100.0);
        }
    }
    for (int t = 0; t < fs_trash_rows(); ++t, y += 112) {   /* a card's trash, while it holds something */
        char sub[48]; fs_trash_row_text(t, sub, sizeof(sub));
        int foc = ncard + t == fs_root_sel;
        if (foc) kb_focus_row(r, th, MX, y, ROW_W, 100);
        sprite_icon(r, ICON_TRASH, 32, MX + 44, y + 50, kb_row_fg(th, foc));
        font_draw(f, r, "Trash", MX + 84, kb_ty(y + 50, 24), 24, FONT_SEMIBOLD, kb_row_fg(th, foc));
        font_draw_tnum_right(f, r, sub, MX + ROW_W - 24, kb_ty(y + 50, 18), 18, FONT_MEDIUM, kb_row_muted(th, foc));
    }
}

static void render_browse(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    /* crumb: drive chip + path, count on the right */
    char dn[32]; fs_drive_label(dn, sizeof(dn));
    int cw = font_measure(f, dn, 20, FONT_SEMIBOLD) + 58;
    draw_rrect(r, MX, 84, cw, 44, KB_R_KEY, th->track);
    sprite_icon(r, fs_remote ? ICON_GLOBE : ICON_SD, 24, MX + 26, 106, th->text);
    font_draw(f, r, dn, MX + 46, kb_ty(106, 20), 20, FONT_SEMIBOLD, th->text);
    font_draw_ellipsis(f, r, fs_crumb_path(), MX + cw + 16, kb_ty(106, 20), 560 - cw, 20, FONT_MEDIUM, th->muted);
    char meta[64], cb[360];
    const char *right;
    fs_count_label(meta, sizeof(meta));
    font_draw_tnum_right(f, r, meta, SCREEN_W - MX, kb_ty(106, 16), 16, FONT_MEDIUM, fs_sel_count() > 0 ? th->text : th->muted);

    int y = 142, vis = MAX_VIS;
    if (fs_banner(cb, sizeof(cb), &right)) {
        draw_rrect(r, MX, 136, ROW_W, 36, 12, th->track);
        if (right) {
            font_draw_tnum(f, r, cb, MX + 16, kb_ty(154, 16), 16, FONT_SEMIBOLD, th->text);
            font_draw_right(f, r, right, MX + ROW_W - 16, kb_ty(154, 16), 16, FONT_MEDIUM, th->muted);
        } else font_draw_ellipsis(f, r, cb, MX + 16, kb_ty(154, 16), ROW_W - 32, 16, FONT_MEDIUM, th->text);
        y = 182; vis = MAX_VIS - 1;
    }
    if (fs_count == 0) { fs_empty_render(ctx, r, MX, y, ROW_W); return; }
    int start = fs_first_row(vis);
    int marking = fs_marking();
    int ix = marking ? 70 : 34, nx = marking ? 112 : 76;
    for (int i = start; i < fs_count && i < start + vis; ++i, y += ROW_H) {
        fs_entry_ensure(i);   /* lazy stat: only rows on screen */
        const f_entry_t *e = &fs_entries[i]; int playing = fs_is_playing(e), foc = (i == fs_sel);
        if (foc) kb_focus_row(r, th, MX, y, ROW_W, ROW_H);
        int cy = y + ROW_H / 2;
        if (marking && strcmp(e->name, "..") != 0) {
            if (e->selected) { draw_rrect(r, MX + 14, cy - 13, 26, 26, 8, th->accent); draw_check(r, MX + 27, cy, th->accent_fg); }
            else draw_rrect(r, MX + 14, cy - 13, 26, 26, 8, foc ? kb_row_muted(th, 1) : th->control);
        }
        if (playing) kb_play_marker(r, th, MX + ix - 12, cy - 12);
        else sprite_icon(r, fs_kind_icon(e->kind), 24, MX + ix, cy, kb_row_fg(th, foc));
        font_draw_ellipsis(f, r, e->name, MX + nx, kb_ty(cy, 21), 600 - nx + 60, 21, FONT_SEMIBOLD, kb_row_fg(th, foc));
        char tag[16], sz[32];
        if (!e->is_dir) { kb_copy(tag, sizeof(tag), fs_ktag(e)); font_draw(f, r, tag, MX + 700, kb_ty(cy, 16), 16, FONT_MEDIUM, kb_row_muted(th, foc)); }
        if (playing) snprintf(sz, sizeof(sz), "Playing");
        else if (e->is_dir) sz[0] = '\0';   /* the folder icon says it */
        else fs_fsize(sz, sizeof(sz), e->size, 0);
        font_draw_tnum_right(f, r, sz, MX + ROW_W - 16, kb_ty(cy, 18), 18, FONT_MEDIUM, playing && !kb_row_focused(foc) ? th->accent_ink : kb_row_muted(th, foc));
    }
}

void files_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { fs_dots_render(ctx, r); return; }
    if (fs_sheet == SHEET_TEXT) {   /* the text viewer takes the content area */
        int xm = fs_xfer_modal();
        if (xm) kb_focus_suppress(1);
        fs_text_render(ctx, r);
        if (xm) { kb_focus_suppress(0); fs_xfer_render(ctx, r); }
        return;
    }
    int over = fs_sheet != SHEET_NONE || fs_xfer_modal();
    if (over) kb_focus_suppress(1);
    if (fs_lvl == LVL_TRASH) { if (over) kb_focus_suppress(0); fs_trash_render(ctx, r); return; }   /* draws its own overlays */
    if (fs_lvl == LVL_ROOTS) {
        static const tabbar_item_t tabs[TAB_COUNT] = {{"Local", -1}, {"Network", -1}, {"Companion", -1}};
        tabbar_render(r, app_font(ctx), app_theme(ctx), TOPBAR_H, TABBAR_TOP, tabs, TAB_COUNT, (int)fs_tab, NULL);
        if (fs_tab == TAB_COMP) fs_net_render(ctx, r);
        else if (fs_tab == TAB_NET) fs_rnet_render(ctx, r);
        else if (ui_console()) fs_c_render_roots(ctx, r);
        else render_roots(ctx, r);
    } else if (ui_console()) fs_c_render_browse(ctx, r);
    else render_browse(ctx, r);
    if (!over) return;
    kb_focus_suppress(0);
    if (fs_xfer_modal() || fs_sheet == SHEET_XFER || fs_sheet == SHEET_RESULT) fs_xfer_render(ctx, r);
    else fs_render_sheet(ctx, r);
}

int fs_page_rows(void) { return ui_dots() ? fs_dots_page_rows() : ui_console() ? fs_c_page_rows() : MAX_VIS; }
