/* SPDX-License-Identifier: AGPL-3.0-only */
/* Cheats screen overlays: the Y options sheet (§4.3) and the first-enable
 * warning (§4.4). Both looks; the sheet slides up (MO_SHEET). */
#include "domains/games/games_cheats_priv.h"
#include "domains/games/retroarch.h"
#include "core/ui.h"
#include "core/icons.h"
#include "core/sprite.h"

#include <stdio.h>

static motion_t g_sheet_mo;
static int g_sh_top;

static int focused_mine(void) {
    const cs_entry_t *c = cheat_store_get(gc_entry_at(g_gc.sel));
    return c && c->kind == CS_CHEAT && c->from == CS_FROM_MINE;
}

static void sheet_rows(void) {
    int n = 0;
    g_gc.sh_rows[n++] = SR_ALL_OFF;
    g_gc.sh_rows[n++] = SR_ADD;
    if (focused_mine()) { g_gc.sh_rows[n++] = SR_EDIT; g_gc.sh_rows[n++] = SR_DELETE; }
    g_gc.sh_rows[n++] = SR_START;
    g_gc.sh_rows[n++] = SR_FILE;
    g_gc.sh_rows[n++] = SR_CODES;
    g_gc.sh_rows[n++] = SR_WARN;
    g_gc.sh_n = n;
    if (g_gc.sh_sel >= n) g_gc.sh_sel = n - 1;
}

void gc_sheet_open(void) {
    g_gc.sh_sel = 0; g_gc.sh_arm = 0; g_sh_top = 0;
    sheet_rows();
    g_gc.mode = CM_SHEET;
    motion_set(&g_sheet_mo, 0);
    motion_to(&g_sheet_mo, 1, MO_SHEET);
}

static void close_sheet(void) { g_gc.mode = CM_LIST; gc_rebuild(); }

void gc_sheet_action(app_ctx_t *ctx, input_action_t act) {
    int row = g_gc.sh_rows[g_gc.sh_sel], e = gc_entry_at(g_gc.sel);
    if (act == ACT_BACK || act == ACT_SEC) { if (g_gc.sh_arm) g_gc.sh_arm = 0; else close_sheet(); return; }
    if (act == ACT_UP || act == ACT_DOWN) {
        int d = act == ACT_DOWN ? 1 : -1;
        if (g_gc.sh_sel + d >= 0 && g_gc.sh_sel + d < g_gc.sh_n) g_gc.sh_sel += d;
        g_gc.sh_arm = 0;
        return;
    }
    int tog = row == SR_START ? CSO_START : row == SR_CODES ? CSO_CODES : row == SR_WARN ? CSO_WARN : -1;
    if (tog >= 0 && (act == ACT_LEFT || act == ACT_RIGHT)) { cheat_store_set_opt(tog, act == ACT_RIGHT); return; }
    if (act != ACT_CONFIRM) return;
    if (tog >= 0) { cheat_store_set_opt(tog, !cheat_store_opt(tog)); return; }
    char m[64];
    switch (row) {
    case SR_ALL_OFF:
        if (cheat_store_on_count() > 0) {
            g_gc.nundo = 0;
            for (int i = 0; i < cheat_store_count(); ++i) if (cheat_store_get(i)->on) g_gc.undo[g_gc.nundo++] = i;
            cheat_store_all_off();
            retroarch_apply_cheats();
            shell_toast(ctx, "All cheats off", 0);
            close_sheet();
        } else if (g_gc.nundo > 0) {
            for (int i = 0; i < g_gc.nundo; ++i) cheat_store_set_on(g_gc.undo[i], 1);
            retroarch_apply_cheats();
            snprintf(m, sizeof(m), g_gc.nundo == 1 ? "1 cheat back on" : "%d cheats back on", g_gc.nundo);
            g_gc.nundo = 0;
            shell_toast(ctx, m, 0);
            close_sheet();
        }
        return;
    case SR_ADD:  gc_form_open(-1); return;
    case SR_EDIT: gc_form_open(e); return;
    case SR_FILE: gc_picker_open(1); return;
    case SR_DELETE:
        if (!g_gc.sh_arm) { g_gc.sh_arm = 1; return; }
        cheat_store_delete_mine(e);
        g_gc.nundo = 0;   /* entries moved: the remembered indexes are stale */
        retroarch_apply_cheats();
        shell_toast(ctx, "Code deleted", 0);
        close_sheet();
        return;
    default: return;
    }
}

void gc_sheet_text(int row, char *t, size_t tc, char *sub, size_t sc, char *val, size_t vc) {
    int on = cheat_store_on_count();
    t[0] = sub[0] = val[0] = '\0';
    switch (row) {
    case SR_ALL_OFF:
        if (on == 0 && g_gc.nundo > 0) snprintf(t, tc, "Turn back on (%d)", g_gc.nundo);
        else { snprintf(t, tc, "Turn all off"); snprintf(val, vc, on ? "%d on" : "None on", on); }
        break;
    case SR_ADD:    snprintf(t, tc, "Add a code"); break;
    case SR_EDIT:   snprintf(t, tc, "Edit this code"); break;
    case SR_DELETE: snprintf(t, tc, "%s", g_gc.sh_arm ? ui_ab("Press A again to delete") : "Delete this code"); break;
    case SR_START:  snprintf(t, tc, "Start with these on"); snprintf(sub, sc, "Cheats turn on when the game starts."); break;
    case SR_FILE:   snprintf(t, tc, "Cheat file"); snprintf(val, vc, "%s", cheat_store_file_label()); break;
    case SR_CODES:  snprintf(t, tc, "Show codes in the list"); break;
    default:        snprintf(t, tc, "Warn before the first cheat"); snprintf(sub, sc, "Asks once per game session."); break;
    }
}

void gc_sheet_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    sheet_rows();
    if (ui_dots()) { gc_dots_sheet(ctx, r); return; }
    int c = m->console, rh = m->sheet_row_h, gap = c ? 8 : 6, tp = c ? ui_px(28) : 20, sp = c ? ui_px(22) : 16;
    int head = c ? 76 : 60, bottom = SCREEN_H - HINTBAR_H, max_h = bottom - TOPBAR_H - 16;
    int fit = ui_rows_fit(max_h - head - 20, rh, gap), vis = g_gc.sh_n < fit ? g_gc.sh_n : fit;
    if (g_gc.sh_sel < g_sh_top) g_sh_top = g_gc.sh_sel;
    if (g_gc.sh_sel >= g_sh_top + vis) g_sh_top = g_gc.sh_sel - vis + 1;
    int h = head + vis * (rh + gap) + 12, x = 24, w = SCREEN_W - 48;
    int y = bottom - h + 2 + (int)((1.0f - motion_get(&g_sheet_mo)) * (float)h);
    kb_veil(r, th, 0, 0, SCREEN_W, bottom);
    SDL_Rect clip = {0, 0, SCREEN_W, bottom};
    SDL_RenderSetClipRect(r, &clip);
    draw_rrect_bordered(r, x, y, w, h + m->panel_r, m->panel_r, KB_PANEL_EDGE, th->bg, th->control);
    font_draw(f, r, "Options", x + 28, kb_ty(y + head / 2 + 2, m->heading_px), m->heading_px, FONT_SEMIBOLD, th->text);
    font_draw_right(f, r, "Cheats", x + w - 28, kb_ty(y + head / 2 + 2, m->meta_px), m->meta_px, FONT_MEDIUM, th->muted);
    char t[64], sub[64], val[CDB_NAME];
    for (int k = 0; k < vis; ++k) {
        int i = g_sh_top + k, row = g_gc.sh_rows[i], foc = i == g_gc.sh_sel, ry = y + head + k * (rh + gap);
        int rx = x + 16, rw = w - 32, tx = rx + m->row_pad, right = rx + rw - m->row_pad;
        gc_sheet_text(row, t, sizeof(t), sub, sizeof(sub), val, sizeof(val));
        SDL_Color fg, mu;
        if (row == SR_DELETE && g_gc.sh_arm) { fg = mu = kb_armed_row(r, th, rx, ry, rw, rh, foc); }
        else { kb_row(r, th, rx, ry, rw, rh, foc); fg = kb_row_fg(th, foc); mu = kb_row_muted(th, foc); }
        if (row == SR_DELETE && !g_gc.sh_arm) {
            fg = kb_row_focused(foc) ? th->inv_fg : th->danger_ink;
            sprite_icon(r, ICON_TRASH, 24, tx + 12, ry + rh / 2, fg);
            tx += 36;
        }
        if (row == SR_START || row == SR_CODES || row == SR_WARN) {
            int tw = kb_toggle_w(), on = cheat_store_opt(row == SR_START ? CSO_START : row == SR_CODES ? CSO_CODES : CSO_WARN);
            kb_toggle(r, th, right - tw, ry + (rh - kb_toggle_h()) / 2, on);
            right -= tw + 14 + font_draw_right(f, r, on ? "On" : "Off", right - tw - 12, kb_ty(ry + rh / 2, sp), sp, FONT_MEDIUM, fg) + 12;
        } else if (row == SR_ADD || row == SR_EDIT || row == SR_FILE) {
            icon_chevron_right(r, right - 6, ry + rh / 2, c ? 14 : 10, mu);
            right -= 28;
        }
        if (val[0]) {
            int vw = font_measure(f, val, sp, FONT_MEDIUM), lim = (right - tx) / 2;
            if (vw > lim) vw = lim;
            font_draw_ellipsis(f, r, val, right - vw, kb_ty(ry + rh / 2, sp), vw, sp, FONT_MEDIUM,
                               row == SR_ALL_OFF && cheat_store_on_count() > 0 && !kb_row_focused(foc) ? th->accent_ink : mu);
            right -= vw + 16;
        }
        if (sub[0]) {
            int ty = ry + rh / 2 - (tp + sp + 4) / 2;
            font_draw_ellipsis(f, r, t, tx, ty, right - tx, tp, FONT_MEDIUM, fg);
            font_draw_ellipsis(f, r, sub, tx, ty + tp + 4, right - tx, sp, FONT_REGULAR, mu);
        } else {
            font_draw_ellipsis(f, r, t, tx, kb_ty(ry + rh / 2, tp), right - tx, tp, FONT_MEDIUM, fg);
        }
    }
    SDL_RenderSetClipRect(r, NULL);
}

const char *gc_sheet_hint(void) {
    int row = g_gc.sh_rows[g_gc.sh_sel];
    if (row == SR_DELETE && g_gc.sh_arm) return "[A] Delete  [B] Keep";
    if (row == SR_START || row == SR_CODES || row == SR_WARN) return "[A] Change  [</>] Change  [B] Close";
    return "[A] Choose  [B] Close";
}

/* ---- first-enable warning (§4.4, §5.1) ---- */
void gc_warn_open(int entry) { g_gc.warn_entry = entry; g_gc.warn_sel = 0; g_gc.mode = CM_WARN; }

void gc_warn_action(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    int *s = &g_gc.warn_sel;
    if (act == ACT_BACK) { g_gc.mode = CM_LIST; return; }
    if (act == ACT_LEFT && *s == 1) *s = 0;
    else if (act == ACT_RIGHT && *s == 0) *s = 1;
    else if (act == ACT_DOWN && *s < 2) *s = 2;
    else if (act == ACT_UP && *s == 2) *s = 0;
    if (act != ACT_CONFIRM) return;
    g_gc.mode = CM_LIST;
    if (*s == 1) return;
    g_gc.warned = 1;
    if (*s == 2) cheat_store_set_opt(CSO_ASK, 0);
    gc_turn_on(g_gc.warn_entry);
    if (g_gc.tab == CT_ON) gc_rebuild();
}

void gc_warn_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { gc_dots_warn(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int c = m->console, w = c ? 800 : 640, pad = c ? 40 : 32, tp = c ? ui_px(32) : 24, bp = c ? ui_px(26) : 20;
    int kh = c ? ui_px(80) : 56, bl = bp + (c ? 12 : 10);
    static const char *body = "Cheats can crash a game or break its in-game save. PocketOS keeps a save state from just before, "
                              "called \xE2\x80\x9C" "before cheats\xE2\x80\x9D.";
    int body_h = font_draw_wrapped(f, NULL, body, 0, 0, w - 2 * pad, bp, bl, FONT_REGULAR, th->text);
    int h = pad + tp + 20 + body_h + 28 + kh + 18 + kh + pad;
    int x = (SCREEN_W - w) / 2, bottom = SCREEN_H - HINTBAR_H, y = (bottom - h) / 2;
    if (y < 8) y = 8;
    kb_veil(r, th, 0, 0, SCREEN_W, bottom);
    draw_rrect_bordered(r, x, y, w, h, m->panel_r, KB_PANEL_EDGE, th->bg, th->control);
    font_draw(f, r, "Turn on cheats?", x + pad, y + pad, tp, FONT_SEMIBOLD, th->text);
    int ky = font_draw_wrapped(f, r, body, x + pad, y + pad + tp + 20, w - 2 * pad, bp, bl, FONT_REGULAR, th->muted) + 28;
    int kw = (w - 2 * pad - 20) / 2;
    static const char *const lab[3] = {"Turn on", "Cancel", "Turn on, don't ask again"};
    int kx[3] = {x + pad, x + pad + kw + 20, x + pad}, kyy[3] = {ky, ky, ky + kh + 18}, kww[3] = {kw, kw, w - 2 * pad};
    for (int i = 0; i < 3; ++i) {
        SDL_Color lg = kb_key(r, th, kx[i], kyy[i], kww[i], kh, i == 0 ? KEY_PRI : KEY_ALPHA, g_gc.warn_sel == i);
        font_draw_center(f, r, lab[i], kx[i] + kww[i] / 2, kb_ty(kyy[i] + kh / 2, m->key_px), m->key_px, FONT_SEMIBOLD, lg);
    }
}
