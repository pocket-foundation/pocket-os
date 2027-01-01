/* SPDX-License-Identifier: AGPL-3.0-only */
/* The two Y sheets of Photos, drawn by one routine: a panel with a title and
 * keys in named pairs. On the wall: sort (by name / by date), slideshow
 * (start / every n s) and trash (move there / open it). In the viewer:
 * slideshow, this photo (show or hide info / lock wallpaper) and move to
 * trash. The trash has its own keys (photos_trash.c). Over the foot of the
 * picture with its own hint row, since the viewer has no hint bar. */
#include "domains/photos/photos_dots.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/types.h"

#include <stdio.h>

void ph_slide_next_interval(void) { ph_slide_s = ph_slide_s == 3 ? 5 : ph_slide_s == 5 ? 10 : ph_slide_s == 10 ? 30 : 3; }

int ph_sheet_move(int sel, input_action_t act, int nk) {
    if (ui_dots()) return act == ACT_UP ? (sel + nk - 1) % nk : act == ACT_DOWN ? (sel + 1) % nk : sel;   /* one under the other */
    int rows = (nk + 1) / 2, row = sel / 2, col = sel & 1;
    if (act == ACT_LEFT || act == ACT_RIGHT) col ^= 1;
    else if (act == ACT_UP) row = (row + rows - 1) % rows;
    else if (act == ACT_DOWN) row = (row + 1) % rows;
    int s = row * 2 + col;
    return s < nk ? s : nk - 1;   /* a last row with one key */
}

/* nk keys, two in a row; `foot` = the viewer's form: no veil, at the foot of the screen, hints inside. */
void ph_sheet_draw(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *sub, const char *const sec[3],
                   const ph_key_t *k, int nk, int sel, const char *note, int foot) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int c = m->console, kh = c ? m->key_h : 56, kw = c ? 340 : 258, kg = c ? 20 : 16, pad = c ? 32 : 28;
    int sp = c ? m->section_px : 16, lp = c ? m->primary_px - 4 : 20, np = ui_meta_px(), tp = ui_title_px();
    int head = c ? 86 : 70, sec_h = sp + (c ? 16 : 12), row_gap = c ? 22 : 16, rows = (nk + 1) / 2;
    int hint_h = foot ? (c ? m->keycap_h + 28 : 56) : 0, note_h = note ? np + 18 : 0;
    int pw = 2 * kw + kg + 2 * pad, ph = head + rows * (sec_h + kh) + (rows - 1) * row_gap + note_h + hint_h + (foot ? 14 : pad);
    int px = (SCREEN_W - pw) / 2, py = foot ? SCREEN_H - 32 - ph : TOPBAR_H + (KB_CONTENT_H - TOPBAR_H - ph) / 2, x = px + pad;
    if (foot) kb_panel_box(r, th, px, py, pw, ph); else kb_panel(r, th, px, py, pw, ph);
    int ty = py + (c ? 48 : 40);
    font_draw(f, r, title, x, kb_ty(ty, tp), tp, FONT_SEMIBOLD, th->text);
    if (sub) {
        int tw = font_measure(f, title, tp, FONT_SEMIBOLD) + 20;
        font_draw_ellipsis(f, r, sub, x + tw, kb_ty(ty + 1, np), pw - 2 * pad - tw, np, FONT_MEDIUM, th->muted);
    }
    int y = py + head;
    for (int i = 0; i < nk; ++i) {
        if (!(i & 1)) {
            if (i) y += kh + row_gap;
            font_draw(f, r, sec[i / 2], x, kb_ty(y + sp / 2, sp), sp, FONT_MEDIUM, th->muted);
            y += sec_h;
        }
        int bx = x + (i & 1) * (kw + kg);
        SDL_Color lg = kb_key(r, th, bx, y, kw, kh, k[i].dim ? KEY_MOD : (kb_key_style_t)k[i].style, sel == i);
        font_draw_center(f, r, k[i].label, bx + kw / 2, kb_ty(y + kh / 2, lp), lp, FONT_SEMIBOLD, k[i].dim ? kb_key_muted(th, sel == i) : lg);
    }
    y += kh;
    if (note) font_draw_ellipsis(f, r, note, x, kb_ty(y + 9 + np / 2 + 4, np), pw - 2 * pad, np, FONT_MEDIUM, th->muted);
    if (foot) shell_draw_hints(ctx, r, x, py + ph - 14 - hint_h / 2 - 15 + (c ? 0 : -3), px + pw - pad,
                               "[Arrows] Move   [A] Choose   [B] Close");
}

int ph_wall_keys(void) { return ph_pick ? 2 : 6; }

/* The wall's options; choosing a lock wallpaper (ph_pick) leaves only sort. */
void ph_wall_sheet(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ph_trash) { pht_sheet(ctx, r, ph_sel, 4, ph_sheet_sel, 0); return; }
    char iv[32], tn[40] = "Trash";
    snprintf(iv, sizeof(iv), "Every %d s", ph_slide_s);
    if (pht_n > 0) snprintf(tn, sizeof(tn), "Trash \xC2\xB7 %d photo%s", pht_n, pht_n == 1 ? "" : "s");
    const ph_key_t k[6] = {{"By name", ph_sort_date ? KEY_ALPHA : KEY_INV, 0}, {"By date", ph_sort_date ? KEY_INV : KEY_ALPHA, 0},
                         {"Start slideshow", KEY_PRI, 0}, {iv, KEY_ALPHA, 0},
                         {"Move to trash", KEY_ALPHA, !pht_can_delete(ph_sel)}, {"Open trash", KEY_ALPHA, 0}};
    const char *const sec[3] = {"Sort", "Slideshow", tn};
    ph_sheet_draw(ctx, r, "Photo options", NULL, sec, k, ph_wall_keys(), ph_sheet_sel, NULL, 0);
}

/* A server's picture can't be the lock wallpaper (its copy is temporary): the key is dimmed and a line says why. */
void ph_viewer_sheet(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ph_trash) { pht_sheet(ctx, r, phv_idx, 2, phv_sheet_sel, 1); return; }
    char iv[32];
    snprintf(iv, sizeof(iv), "Every %d s", ph_slide_s);
    int ok = phv_wall_ok();
    const ph_key_t k[5] = {{"Start slideshow", KEY_PRI, 0}, {iv, KEY_ALPHA, 0},
                         {phv_info ? "Hide info" : "Show info", KEY_ALPHA, 0}, {"Lock wallpaper", KEY_ALPHA, !ok}, {"Move to trash", KEY_ALPHA, 0}};
    static const char *const sec[3] = {"Slideshow", "This photo", "Delete"};
    ph_sheet_draw(ctx, r, "Photo options", phv_idx >= 0 && phv_idx < ph_count ? ph_entries[phv_idx].name : NULL, sec, k, ph_remote ? 4 : 5,
          phv_sheet_sel, ok ? NULL : "A picture on a server: copy it to the card to use it as the lock wallpaper.", 1);
}
