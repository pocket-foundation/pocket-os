/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The reading level: picks the view for the open book (EPUB: ebook_read.c,
 * comic / PDF: ebook_pgview.c), the "no book open" and unsupported-file
 * states, the demo sample pages, and the paper colours. The shelf level is
 * ebook_wall.c. */
#include "domains/ebook/ebook_dots.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "domains/ebook/ebook_turn.h"
#include "core/prefs.h"
#include "core/types.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int LINE_HEIGHTS[4] = {40, 48, 54, 60};

static const char *SAMPLE_PAGES[4] = {
    "Chapter I — Quiet Interfaces\n"
    "A handheld reader succeeds when its frame disappears. With crisp serif glyphs, "
    "generous margins, and steady lighting, attention settles directly onto the page "
    "without toolbars competing for the eye.\n"
    "Turn pages smoothly with Left and Right, adjust type between 26, 30, and 34 pixels "
    "with Y, or toggle the Warm Paper tint with X for late-night reading.",

    "Chapter II — Paper and Contrast\n"
    "Warm paper hues reduce harsh blue glare while preserving crisp ink contrast across "
    "every paragraph. Whether reading technical manuals or long-form essays, steady rhythm "
    "and clean line spacing keep fatigue low across hours of travel.\n"
    "Meanwhile, background audio stays untouched so ambient music continues playing seamlessly.",

    "Chapter III — Portable Libraries\n"
    "Books placed in your Books or Ebooks folders appear automatically on the Shelf in "
    "natural order. Only EPUB and PDF book editions belong here, keeping comics and raw "
    "file trees cleanly separated in their own views.\n"
    "Each volume remembers the exact page where you paused.",

    "Chapter IV — Returning Home\n"
    "Pressing Back from the distraction-free reader restores the chrome and returns to "
    "your Shelf right where you left off. Catalogs on the third tab connect to OPDS 1.2 "
    "servers so public-domain collections stay one button away."
};

void eb_paper_colors(const theme_t *th, SDL_Color *bg, SDL_Color *fg, SDL_Color *mu) {
    int dark = (th->ebook_bg.r + th->ebook_bg.g + th->ebook_bg.b) < 300;
    SDL_Color wbg = dark ? (SDL_Color){30, 26, 20, 255} : (SDL_Color){246, 234, 206, 255};
    SDL_Color wfg = dark ? (SDL_Color){217, 205, 180, 255} : (SDL_Color){44, 33, 22, 255};
    SDL_Color wmu = dark ? (SDL_Color){160, 148, 126, 255} : (SDL_Color){132, 112, 86, 255};
    *bg = eb_warm_paper ? wbg : th->ebook_bg;
    *fg = eb_warm_paper ? wfg : th->ebook_text;
    *mu = eb_warm_paper ? wmu : th->ebook_muted;
}

static SDL_Color mix(SDL_Color a, SDL_Color b, int pct_b) {
    return (SDL_Color){(Uint8)((a.r * (100 - pct_b) + b.r * pct_b) / 100),
                       (Uint8)((a.g * (100 - pct_b) + b.g * pct_b) / 100),
                       (Uint8)((a.b * (100 - pct_b) + b.b * pct_b) / 100), 255};
}

static void render_reader_body(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int fs = shell_is_fullscreen(ctx);
    int top = fs ? 0 : TOPBAR_H;
    int bot = fs ? SCREEN_H : (SCREEN_H - HINTBAR_H);
    if (ui_dots()) {
        int have = eb_book_cnt > 0 && eb_open_idx >= 0 && eb_open_idx < eb_book_cnt;
        top = 0;
        if (!have) { ebd_cant(ctx, r, "No book open", "Choose a book from your shelf to start reading."); return; }
        if (!eb_readable(&eb_books[eb_open_idx])) { ebd_cant(ctx, r, "Can't open this book", "This file type isn't supported yet."); return; }
        if (eb_open_failed) { ebd_cant(ctx, r, "Can't open this book", eb_open_reason()); return; }
    }
    if (eb_book_cnt <= 0 || eb_open_idx < 0 || eb_open_idx >= eb_book_cnt) {
        empty_state_t es = {PH_BOOK, "No book open",
            "Choose a book from your shelf to start reading.", "Open Shelf", "[A] Open Shelf  [B] Back"};
        empty_state_render(r, f, th, 0, top, SCREEN_W, bot - top, &es);
        return;
    }
    const book_t *b = &eb_books[eb_open_idx];
    if (b->is_epub) { eb_read_render(ctx, r, b, top, bot); return; }
    if (b->kind == BK_COMIC || b->kind == BK_PDF) { eb_pages_render(ctx, r, b, top, bot); return; }
    if (!eb_demo_mode() && b->path[0]) {
        empty_state_t es = {PH_BOOK, "Can't open this book",
            "This file type isn't supported yet.", NULL, "[B] Shelf"};
        empty_state_render(r, f, th, 0, top, SCREEN_W, bot - top, &es);
        return;
    }

    SDL_Color bg, fg, mu;
    eb_paper_colors(th, &bg, &fg, &mu);

    draw_rect(r, 0, top, SCREEN_W, bot - top, bg);
    char opts[64], pg[48];
    const sys_prefs_t *pf = prefs_get();
    int fsz = prefs_reader_px(pf->reader_size), lh = LINE_HEIGHTS[pf->reader_size & 3];
    snprintf(opts, sizeof(opts), "%s%s", eb_size_name(pf->reader_size), eb_warm_paper ? " \xC2\xB7 warm paper" : "");
    snprintf(pg, sizeof(pg), "Page %d of %d", b->cur_page, b->total_pages);
    const ui_metrics_t *um = ui_m();
    int hp = um->console ? um->meta_px : 18, fp = um->console ? um->meta_px : 16, hy = um->console ? top + 22 : top + 26;
    font_draw_ellipsis(f, r, b->title, 84, hy, 560, hp, FONT_SEMIBOLD, mu);
    font_draw_tnum_right(f, r, opts, SCREEN_W - 84, hy, hp, FONT_MEDIUM, mu);

    int page_slot = ((b->cur_page - 1) + b->sample_idx) % 4;
    if (page_slot < 0) page_slot = 0;
    font_draw_wrapped(f, r, SAMPLE_PAGES[page_slot], 84, top + 80, SCREEN_W - 168,
                      fsz, lh, pf->reader_serif ? FONT_SERIF : FONT_REGULAR, fg);

    /* progress: flat track + ink fill on the paper, page counter right */
    int by = bot - (fs ? 80 : 40), bw = SCREEN_W - 168 - (um->console ? 190 : 150);
    draw_rrect(r, 84, by, bw, 10, 5, mix(bg, mu, 35));
    if (b->total_pages > 0) {
        int fw = bw * b->cur_page / b->total_pages;
        draw_rrect(r, 84, by, fw < 10 ? 10 : fw, 10, 5, fg);
    }
    font_draw_tnum_right(f, r, pg, SCREEN_W - 84, kb_ty(by + 5, fp), fp, FONT_MEDIUM, mu);
    if (fs) {
        /* own hint row: legends in paper ink (the shell bar assumes theme text on theme bg) */
        static const char *const keys[4] = {"</>", "Y", "X", "B"};
        static const char *const labs[4] = {"Page", "Font size", "Warm paper", "Back"};
        int hx = 84, lp = um->console ? um->hint_px : 18;
        int ky = um->console ? bot - 12 - um->keycap_h : bot - 52, ly = um->console ? ky + um->keycap_h / 2 : bot - 34;
        for (int i = 0; i < 4; ++i) {
            hx += kb_keychip(r, f, th, hx, ky, keys[i]) + 10;
            font_draw(f, r, labs[i], hx, kb_ty(ly, lp), lp, FONT_MEDIUM, fg);
            hx += font_measure(f, labs[i], lp, FONT_MEDIUM) + 26;
        }
    }
}

void ebook_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (eb_lvl == EB_LVL_READ) {   /* page turns slide (ebook_turn.c) */
        eb_turn_prepare(ctx, r, render_reader_body);
        render_reader_body(ctx, r);
        int fs = shell_is_fullscreen(ctx);
        /* the page slides, the hints stay put; text books also keep their progress
         * line still (eb_read_render: bot - 80 / - 40), pdf / comic pages run to the hints */
        int bot = SCREEN_H - HINTBAR_H, kind = eb_open_idx >= 0 ? eb_books[eb_open_idx].kind : 0;
        if (kind != BK_PDF && kind != BK_COMIC) bot = (fs ? SCREEN_H - 80 : SCREEN_H - HINTBAR_H - 40) - 12;
        if (ui_dots() && kind == BK_EPUB) bot = DK_BOT;   /* the chapter and the percent under it stay put */
        eb_turn_overlay(r, fs || ui_dots() ? 0 : TOPBAR_H, bot);
    }
    else eb_shelf_render(ctx, r);
}
