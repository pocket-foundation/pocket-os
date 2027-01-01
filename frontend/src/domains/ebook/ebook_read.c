/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* EPUB reading view: flat paper, the current chapter page (ebook_doc.c),
 * book / chapter header, progress footer and, in fullscreen, its own hint row
 * until the first key press. Keys: Left/Right / A / L1 / R1 page, L2/R2
 * chapter, X bookmark this page, Y reader menu (font size is there), B back. */
#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_doc.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/prefs.h"

#include <stdio.h>

#define MARGIN_X 84

static const int LINE_H[4] = {42, 48, 54, 60};

/* The fullscreen key hint row shows until the first key press of this opening
 * (like the comic hint band) and stays hidden until the book is reopened. */
static int g_hints = 1;
void eb_read_opened(void) { g_hints = 1; ebd_opened(); }

static SDL_Color mix(SDL_Color a, SDL_Color b, int pct_b) {
    return (SDL_Color){(Uint8)((a.r * (100 - pct_b) + b.r * pct_b) / 100),
                       (Uint8)((a.g * (100 - pct_b) + b.g * pct_b) / 100),
                       (Uint8)((a.b * (100 - pct_b) + b.b * pct_b) / 100), 255};
}

void eb_read_render(app_ctx_t *ctx, SDL_Renderer *r, const book_t *b, int top, int bot) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int fs = shell_is_fullscreen(ctx);
    SDL_Color bg, fg, mu;
    eb_paper_colors(th, &bg, &fg, &mu);
    if (eb_open_failed || !ed_is_open()) {
        empty_state_t es = {PH_BOOK, "Can't open this book",
            "This EPUB is damaged or uses a layout the reader can't open.", NULL, "[B] Shelf"};
        empty_state_render(r, f, th, 0, top, SCREEN_W, bot - top, &es);
        return;
    }
    if (ui_dots()) { ebd_page(ctx, r, b, g_hints); eb_menu_render(ctx, r, top, bot); return; }
    draw_rect(r, 0, top, SCREEN_W, bot - top, bg);

    const sys_prefs_t *pf = prefs_get();
    int by = bot - (fs ? 80 : 40);
    el_metrics_t m = {SCREEN_W - 2 * MARGIN_X, by - 28 - (top + 72), prefs_reader_px(pf->reader_size),
                      LINE_H[pf->reader_size & 3], pf->reader_serif ? 1 : 0};
    ed_layout(f, &m);

    const char *chap = ed_chapter_title();
    const ui_metrics_t *um = ui_m();
    int hp = um->console ? um->meta_px : 18, fp = um->console ? um->meta_px : 16, hy = um->console ? top + 22 : top + 26;
    int tw = chap ? 440 : SCREEN_W - 2 * MARGIN_X;
    font_draw_ellipsis(f, r, b->title, MARGIN_X, hy, tw, hp, FONT_SEMIBOLD, mu);
    if (chap) {
        int cw = font_measure(f, chap, hp, FONT_MEDIUM), maxw = SCREEN_W - 2 * MARGIN_X - tw - 32;
        if (cw > maxw) cw = maxw;
        font_draw_ellipsis(f, r, chap, SCREEN_W - MARGIN_X - cw, hy, maxw, hp, FONT_MEDIUM, mu);
    }
    ed_draw(f, r, MARGIN_X, top + 72, fg, mu);

    /* progress: flat track + ink fill and the percent, both whole book (chapter
     * pages re-flow with the font size, so they are not shown as a unit here) */
    int pm = ed_permille(), bw = SCREEN_W - 2 * MARGIN_X - (um->console ? 200 : 170);
    char pg[48];
    snprintf(pg, sizeof(pg), "%d%%", pm / 10);
    draw_rrect(r, MARGIN_X, by, bw, 10, 5, mix(bg, mu, 35));
    int fw = bw * pm / 1000;
    draw_rrect(r, MARGIN_X, by, fw < 10 ? 10 : fw, 10, 5, fg);
    font_draw_tnum_right(f, r, pg, SCREEN_W - MARGIN_X, kb_ty(by + 5, fp), fp, FONT_MEDIUM, mu);

    if (fs && g_hints && !eb_menu_is_open()) {
        /* own hint row: legends in paper ink (the shell bar assumes theme text on theme bg) */
        static const char *const keys[5] = {"</>", "L2/R2", "X", "Y", "B"};
        static const char *const labs[5] = {"Page", "Chapter", "Bookmark", "Menu", "Back"};
        int hx = um->console ? 32 : MARGIN_X, lp = um->console ? um->hint_px : 18;
        int ky = um->console ? bot - 12 - um->keycap_h : bot - 52, ly = um->console ? ky + um->keycap_h / 2 : bot - 34;
        for (int i = 0; i < 5; ++i) {
            hx += kb_keychip(r, f, th, hx, ky, keys[i]) + 10;
            font_draw(f, r, labs[i], hx, kb_ty(ly, lp), lp, FONT_MEDIUM, fg);
            hx += font_measure(f, labs[i], lp, FONT_MEDIUM) + (um->console ? 20 : 24);
        }
    }
    eb_menu_render(ctx, r, top, bot);
}

/* Reading level, any kind (Back is handled by the screen). */
void eb_read_action(app_ctx_t *ctx, book_t *b, input_action_t act) {
    if (!eb_readable(b) || eb_open_failed) return;   /* unsupported or damaged file: only Back */
    g_hints = 0;
    if (b->kind == BK_COMIC || b->kind == BK_PDF) { eb_pages_action(ctx, act); return; }
    if (b->is_epub) {
        if (act == ACT_RIGHT || act == ACT_CONFIRM || act == ACT_R1) ed_page(+1);
        else if (act == ACT_LEFT || act == ACT_L1) ed_page(-1);
        else if (act == ACT_R2) ed_chapter(+1);
        else if (act == ACT_L2) ed_chapter(-1);
        else if (act == ACT_CTX) eb_toggle_mark(ctx);   /* X: bookmark this page; font size lives in the menu */
        else if (act == ACT_SEC) eb_menu_show();
        return;
    }
    if (act == ACT_LEFT || act == ACT_L2) {   /* demo sample pages */
        if (b->cur_page > 1) b->cur_page--;
    } else if (act == ACT_RIGHT || act == ACT_R2) {
        if (b->cur_page < b->total_pages) b->cur_page++;
    } else if (act == ACT_SEC) {
        eb_cycle_font(ctx);
    } else if (act == ACT_CTX) {
        eb_toggle_paper(ctx);
    }
}
