/* SPDX-License-Identifier: AGPL-3.0-only */
/* Renderers for the media sheets: equaliser, list panels (sleep timer,
 * options) and display / visualiser. Overlay panels = veil + bg fill + 2 px
 * control edge (kb_panel). Modern ui = Keybed sizes; console ui = Roomy:
 * 84 px rows with inverse focus, 28 / 20 px type, every option in the same
 * list (it scrolls when it does not fit). */
#include "domains/media/media_sheets.h"
#include "domains/media/media_session.h"
#include "core/icons.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "core/kb_form.h"
#include "domains/media/media_ui.h"

#include <stdio.h>
#include <string.h>

/* Title row: modern 72 px (24 / 16 px), console 84 px (32 / 20 px). */
int media_sheet_title_h(void) { return ui_console() ? 84 : 72; }

void media_sheet_title(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
                       const char *title, const char *right) {
    int tp = ui_title_px(), mp = ui_meta_px(), cy = y + (ui_console() ? 44 : 38), tw = w - 56;
    if (right) tw -= font_draw_tnum_right(f, r, right, x + w - 28, kb_ty(cy, mp), mp, FONT_MEDIUM, th->muted) + 24;
    font_draw_ellipsis(f, r, title, x + 28, kb_ty(cy, tp), tw, tp, FONT_SEMIBOLD, th->text);
}

/* Bipolar level: 10 px track, centre tick, fill from the centre to db. */
static void eq_meter(SDL_Renderer *r, const theme_t *th, int x, int cy, int w, int db, int adjusting, int foc) {
    int t = ui_console() ? 14 : 10, hf = t / 2, mid = x + w / 2, half = w / 2 - hf, inv = kb_row_focused(foc);
    draw_rrect(r, x, cy - hf, w, t, hf, inv ? th->inv_muted : th->track);
    int len = (db * half) / MEDIA_EQ_MAX_DB;
    SDL_Color fc = adjusting ? th->accent : (inv ? th->inv_fg : th->text);
    if (len > 0) draw_rrect(r, mid, cy - hf, len + hf, t, hf, fc);
    else if (len < 0) draw_rrect(r, mid + len - hf, cy - hf, -len + hf, t, hf, fc);
    draw_rect(r, mid - 1, cy - hf - 6, 2, t + 12, inv ? th->inv_muted : th->muted);
}

void media_sheet_render_eq(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    static const char *const sub[MEDIA_EQ_BANDS] = {"Low end · 120 Hz", "Voices · 1 kHz", "Detail · 8 kHz"};
    int con = m->console, lp = con ? m->primary_px : 21, sp = ui_meta_px(), vp = con ? m->secondary_px : 20;
    const int rh = con ? m->sheet_row_h + 12 : 76, gap = con ? 8 : 0, w = con ? 780 : 680;
    const int h = media_sheet_title_h() + (MEDIA_EQ_BANDS + 1) * (rh + gap) + (con ? 12 : 24), x = (SCREEN_W - w) / 2, y = (KB_CONTENT_H - h) / 2;
    kb_panel(r, th, x, y, w, h);
    media_sheet_title(r, f, th, x, y, w, "Equaliser", media_eq_is_flat() ? "Flat · off" : "On");
    const int rx = x + 16, rw = w - 32, mx = con ? 300 : 250, mw = rw - mx - (con ? 140 : 110);
    for (int i = 0, ry = y + media_sheet_title_h(); i <= MEDIA_EQ_BANDS; ++i, ry += rh + gap) {
        int foc = (st->eq_row == i), cy = ry + rh / 2;
        kb_list_row(r, th, rx, ry, rw, rh, foc);
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        if (i == MEDIA_EQ_BANDS) {
            font_draw(f, r, "Reset to flat", rx + 28, kb_ty(cy, lp), lp, FONT_SEMIBOLD, media_eq_is_flat() ? mu : fg);
            continue;
        }
        int adj = foc && st->eq_adjust, db = media_eq_band(i);
        font_draw(f, r, media_eq_band_name(i), rx + 28, kb_ty(cy - (con ? 15 : 12), lp), lp, FONT_SEMIBOLD, fg);
        font_draw(f, r, sub[i], rx + 28, kb_ty(cy + (con ? 19 : 15), sp), sp, FONT_MEDIUM, mu);
        char v[16];
        if (db) snprintf(v, sizeof(v), "%+d", db); else snprintf(v, sizeof(v), "0");
        SDL_Color ink = adj ? (kb_row_focused(foc) ? th->inv_fg : th->accent_ink) : fg;
        int vx = rx + rw - 24;   /* value column, arrows either side while adjusting */
        if (adj) draw_tri(r, (float)vx - 8, (float)cy - 6, (float)vx - 8, (float)cy + 6, (float)vx, (float)cy, ink);
        font_draw_tnum_right(f, r, v, vx - 22, kb_ty(cy, vp), vp, FONT_SEMIBOLD, ink);
        if (adj) { float lx = (float)(vx - 22 - (con ? 54 : 44) - 14); draw_tri(r, lx + 8, (float)cy - 6, lx + 8, (float)cy + 6, lx, (float)cy, ink); }
        eq_meter(r, th, rx + mx, cy, mw, db, adj, foc);
    }
}

typedef struct { const media_sheet_state_t *st; int more; } list_ctx_t;   /* more: first compact row */

/* Row tile: options get an icon tile (stop = red tile, white square); the
 * sleep list has none. Returns the label x. */
static int row_tile(SDL_Renderer *r, const theme_t *th, int i, int danger, int x, int cy, int foc) {
    const ui_metrics_t *m = ui_m();
    int con = m->console, ts = con ? m->icon_tile : 40, ip = con ? m->icon_px : 24, rad = con ? 16 : 10;
    int inv = kb_row_focused(foc), ty = cy - ts / 2;
    if (danger) {
        draw_rrect(r, x, ty, ts, ts, rad, th->danger);
        icon_stop(r, x + ts / 2, cy, con ? 20 : 14, th->danger_fg);
    } else {
        draw_rrect(r, x, ty, ts, ts, rad, inv ? th->inv_fg : th->surface_2);
        sprite_icon(r, media_option_icon(i), ip, x + ts / 2, cy, inv ? th->inv_fill : th->text);
    }
    return x + ts + (con ? 20 : 16);
}

static const char *row_hotkey(const char *label) {
    if (!label) return NULL;
    if (strcmp(label, "Subtitles") == 0) return "Up";
    if (strcmp(label, "Audio track") == 0 || strcmp(label, "Up next") == 0) return "Down";
    if (strcmp(label, "Speed") == 0) return "F1";
    if (strcmp(label, "Repeat") == 0 || strcmp(label, "Aspect") == 0) return "F2";
    if (strcmp(label, "Fullscreen visualiser") == 0) return "X";
    if (strcmp(label, "Stop playback") == 0) return media_remote_on() ? NULL : "R3";   /* there R3 brings the sound back */
    return NULL;
}

/* One row: [tile] label ......... [hotkey] value | toggle  [chevron slot]. The chevron
 * slot is kept on every options row so values line up in one column. */
static void list_row(app_ctx_t *ctx, SDL_Renderer *r, int i, int x, int y, int w, int h, int foc, void *u) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    const media_sheet_state_t *st = ((const list_ctx_t *)u)->st;
    static const char *sleep_names[SLEEP_COUNT] = {"Off", "15 minutes", "30 minutes", "60 minutes"};
    static const char *sleep_desc[SLEEP_COUNT] = {"Keep playing until stopped", "Pause playback after 15 minutes",
                                                  "Pause playback after 30 minutes", "Pause playback after 60 minutes"};
    char val[48] = "";
    const char *label, *sub = NULL;
    int slp = st->kind == MEDIA_SHEET_SLEEP, active = 0, kind = 0;
    if (slp) { label = sleep_names[i]; sub = sleep_desc[i]; active = (int)media_prefs_get()->sleep_timer == i; }
    else label = media_option_row(i, val, sizeof(val), &kind);
    int con = m->console, cmp = !slp && i >= ((const list_ctx_t *)u)->more;   /* "more options": compact type */
    int lp = cmp ? (ui_value_px()) : (ui_label_px()), sp = ui_meta_px();
    int vp = con ? m->secondary_px : (cmp ? 16 : 18);
    int inv = kb_row_focused(foc), cy = y + h / 2, pad = 16;   /* tile edge = title edge (panel x + 28) */
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    int tx = slp ? x + pad : row_tile(r, th, i, kind == 2, x + pad, cy, foc), right = x + w - pad;
    if (kind == 1) icon_chevron_right(r, right - 6, cy, con ? 14 : 12, mu);
    right -= 30;
    if (kind == 3) {
        int tw = kb_toggle_w();
        kb_toggle(r, th, right - tw, cy - kb_toggle_h() / 2, val[1] == 'n');
        right -= tw + 20;
    } else if (active) {
        right -= font_draw_right(f, r, "Active", right, kb_ty(cy, vp), vp, FONT_SEMIBOLD, inv ? th->inv_fg : th->accent_ink) + 20;
    } else if (kind != 2 && val[0]) {
        right -= font_draw_tnum_right(f, r, val, right, kb_ty(cy, vp), vp, FONT_MEDIUM, mu) + 20;
    }
    const char *hk = slp ? NULL : row_hotkey(label);
    if (hk) {
        int kw = kb_keychip(NULL, f, th, 0, 0, hk);
        int kh = m->keycap_h;
        kb_keychip_on(r, f, th, right - kw, cy - kh / 2, hk, inv ? KEY_INV : KEY_ALPHA);
        right -= kw + 16;
    }
    SDL_Color lc = kind == 2 && !inv ? th->danger_ink : fg;
    int ly = sub ? cy - (con ? 15 : 12) : cy;
    font_draw_ellipsis(f, r, label, tx, kb_ty(ly, lp), right - tx, lp, FONT_SEMIBOLD, lc);
    if (sub) font_draw_ellipsis(f, r, sub, tx, kb_ty(cy + (con ? 19 : 13), sp), right - tx, sp, FONT_MEDIUM, mu);
}

/* Console UI Y menu: compact 2-column frosted-glass card grid (no scrolling). */
static void render_options_grid(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    int n = media_options_count(), sel = st->opt_sel;
    int rows = (n + 1) / 2, pad = 26, gap = 12, hdr_h = 74;
    int ch = rows > 5 ? 72 : 84, w = 900, cw = (w - 2 * pad - gap) / 2;
    int h = hdr_h + rows * ch + (rows - 1) * gap + pad;
    int x = (SCREEN_W - w) / 2, py = (SCREEN_H - h) / 2;
    if (py < 24) py = 24;

    draw_rrect(r, x, py, w, h, 32, ui_dots() ? app_theme(ctx)->surface_2 : (SDL_Color){18, 20, 30, 255});
    draw_ring(r, x, py, w, h, 32, 2, (SDL_Color){255, 255, 255, 44});

    const ui_metrics_t *m = ui_m();
    const char *hdr = media_session_tab() == MEDIA_TAB_VIDEO ? "Video options" : "Music options";
    font_draw(f, r, hdr, x + pad, kb_ty(py + 38, m->heading_px), m->heading_px, FONT_BOLD, (SDL_Color){248, 248, 252, 255});
    font_draw_right(f, r, ui_ab("Y / B  Close"), x + w - pad, kb_ty(py + 38, m->meta_px), m->meta_px, FONT_MEDIUM, (SDL_Color){184, 190, 206, 220});

    static kb_slide_t g_grid_slide;
    for (int i = 0; i < n; ++i) {
        int col = i & 1, row = i / 2;
        int cx = x + pad + col * (cw + gap), cy = py + hdr_h + row * (ch + gap);
        char val[48] = ""; int kind = 0;
        media_option_row(i, val, sizeof(val), &kind);
        SDL_Color bg = (kind == 2) ? (SDL_Color){116, 28, 32, 255} : (SDL_Color){36, 40, 54, 255};
        draw_rrect(r, cx, cy, cw, ch, 20, bg);
    }
    {
        int col = sel & 1, row = sel / 2;
        int cx = x + pad + col * (cw + gap), cy = py + hdr_h + row * (ch + gap);
        kb_focus_slide(r, th, &g_grid_slide, cx, cy, cw, ch);
    }
    for (int i = 0; i < n; ++i) {
        int col = i & 1, row = i / 2, foc = (i == sel);
        int cx = x + pad + col * (cw + gap), cy = py + hdr_h + row * (ch + gap);
        char val[48] = ""; int kind = 0;
        const char *label = media_option_row(i, val, sizeof(val), &kind);
        int danger = (kind == 2);

        SDL_Color fg = foc ? (danger ? (SDL_Color){176, 32, 32, 255} : (SDL_Color){24, 26, 36, 255})
                           : (SDL_Color){246, 246, 250, 255};
        SDL_Color mu = foc ? (SDL_Color){92, 98, 116, 255} : (SDL_Color){188, 194, 210, 230};
        int mid = cy + ch / 2;
        if (danger) icon_stop(r, cx + 30, mid, 18, fg);
        else sprite_icon(r, media_option_icon(i), 28, cx + 30, mid, fg);

        int rx = cx + cw - 16;
        const char *hk = row_hotkey(label);
        if (hk) {
            int kw = font_measure(f, hk, m->meta_px, FONT_BOLD) + 18;
            SDL_Color hbg = foc ? (SDL_Color){26, 28, 38, 224} : (SDL_Color){255, 255, 255, 34};
            SDL_Color hfg = foc ? (SDL_Color){246, 246, 250, 255} : (SDL_Color){236, 240, 248, 240};
            draw_rrect(r, rx - kw, mid - 15, kw, 30, 10, hbg);
            font_draw_center(f, r, hk, rx - kw / 2, kb_ty(mid, m->meta_px), m->meta_px, FONT_BOLD, hfg);
            rx -= kw + 10;
        }
        int tx = cx + 56, tw = rx - tx;
        if (val[0] && !danger) {
            font_draw_ellipsis(f, r, label, tx, kb_ty(mid - 12, m->secondary_px), tw, m->secondary_px, FONT_BOLD, fg);
            font_draw_ellipsis(f, r, val, tx, kb_ty(mid + 14, m->meta_px), tw, m->meta_px, FONT_MEDIUM, mu);
        } else {
            font_draw_ellipsis(f, r, label, tx, kb_ty(mid, m->secondary_px), tw, m->secondary_px, FONT_BOLD, fg);
        }
    }
}

/* Options: the everyday rows, a plain "more options" label, then the compact
 * rows (the pause drawer's pattern, docs/ux/02 §1.5). One list, nothing
 * hidden: it scrolls by pixels so the cursor (and the label above the first
 * compact row) stays in view. */
static void render_options(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_console()) { render_options_grid(st, ctx, r); return; }
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    static kb_slide_t slide;
    static motion_t scroll;
    static int scroll_t;
    int con = m->console, n = media_options_count(), more = media_options_more(), sel = st->opt_sel;
    int rh = con ? m->sheet_row_h : 64, rc = con ? ui_px(72) : 56, gap = con ? 8 : 0, lab_h = con ? m->section_px + 30 : 44;
    int ys[32], y = 0, lab_y = 0;
    if (n > 32) n = 32;
    for (int i = 0; i < n; ++i) {
        if (i == more) { lab_y = y; y += lab_h; }
        ys[i] = y;
        y += (i < more ? rh : rc) + gap;
    }
    int total = y - gap, w = con ? 820 : 640, top_y = TOPBAR_H + 18, avail = KB_CONTENT_H - 18 - top_y;
    int box = avail - media_sheet_title_h() - 18;
    if (box > total) box = total;
    int sh = sel < more ? rh : rc, want = sel == more ? lab_y : ys[sel];
    if (want < scroll_t) scroll_t = want;
    if (ys[sel] + sh > scroll_t + box) scroll_t = ys[sel] + sh - box;
    if (scroll_t > total - box) scroll_t = total - box;
    if (scroll_t < 0 || sel == 0) scroll_t = 0;
    int h = media_sheet_title_h() + box + 18, x = (SCREEN_W - w) / 2, py = top_y + (avail - h) / 2;
    if (con) {
        kb_veil(r, th, 0, 0, SCREEN_W, KB_CONTENT_H);
        draw_rrect(r, x + 2, py + 10, w - 4, h, 32, (SDL_Color){0, 0, 0, 76});
        draw_rrect(r, x, py, w, h, 30, ui_dots() ? app_theme(ctx)->surface_2 : (SDL_Color){18, 20, 30, 224});
        draw_ring(r, x, py, w, h, 30, 2, (SDL_Color){255, 255, 255, 42});
        draw_rect(r, x + 24, py + media_sheet_title_h() - 4, w - 48, 2, (SDL_Color){255, 255, 255, 24});
    } else kb_panel(r, th, x, py, w, h);
    char right[24] = "";
    if (total > box) snprintf(right, sizeof(right), "%d / %d", sel + 1, n);
    const char *hdr = media_session_tab() == MEDIA_TAB_VIDEO ? "Video options" : "Music options";
    media_sheet_title(r, f, th, x, py, w, hdr, right[0] ? right : NULL);
    int lx = x + 12, lw = w - 24, ly = py + media_sheet_title_h(), oy = ly - motion_follow(&scroll, scroll_t, MO_SCROLL);
    SDL_Rect clip = {x, ly, w, box};
    SDL_RenderSetClipRect(r, &clip);
    for (int i = 0; i < n && con; ++i) kb_row(r, th, lx, oy + ys[i], lw, i < more ? rh : rc, 0);
    kb_focus_slide(r, th, &slide, lx, oy + ys[sel], lw, sh);
    if (more < n) kb_section_label(r, f, th, lx + 16, oy + lab_y + lab_h - (con ? m->section_px : 16) - 14, lw - 32, "More options", NULL);
    list_ctx_t lc = {st, more};
    for (int i = 0; i < n; ++i) {
        int yy = oy + ys[i], hh = i < more ? rh : rc;
        if (yy + hh < ly || yy > ly + box) continue;
        list_row(ctx, r, i, lx, yy, lw, hh, i == sel, &lc);
    }
    SDL_RenderSetClipRect(r, NULL);
}

void media_sheet_render_list(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    if (st->kind == MEDIA_SHEET_OPTIONS) { render_options(st, ctx, r); return; }
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    char right[32] = "";
    int n, sel, rh, con = m->console, slp = st->kind == MEDIA_SHEET_SLEEP;
    const char *title;
    if (slp) { n = SLEEP_COUNT; sel = st->sleep_sel; rh = con ? m->sheet_row_h + 8 : 64; title = "Sleep timer"; }
    else { n = media_options_count(); sel = st->opt_sel; rh = con ? m->sheet_row_h : 64; title = "Options"; }
    /* between the top bar and the hint bar, 24 px clear of each */
    int gap = con ? 8 : 0, w = con ? 760 : 640, top_y = TOPBAR_H + 24, avail = KB_CONTENT_H - 24 - top_y;
    int vis = ui_rows_fit(avail - media_sheet_title_h() - 16, rh, gap);   /* both UIs scroll when the list outgrows it */
    if (vis > n) vis = n;
    static int top;   /* scroll so the cursor stays in view */
    if (sel < top) top = sel;
    if (sel >= top + vis) top = sel - vis + 1;
    if (top > n - vis) top = n - vis;
    if (top < 0) top = 0;
    int lh = vis * (rh + gap) - gap, h = media_sheet_title_h() + lh + 16, x = (SCREEN_W - w) / 2, y = top_y + (avail - h) / 2;
    kb_panel(r, th, x, y, w, h);
    int rem = media_sleep_remaining_sec();
    if (slp && rem > 0) snprintf(right, sizeof(right), "%02d:%02d left", rem / 60, rem % 60);
    else if (vis < n) snprintf(right, sizeof(right), "%d / %d", sel + 1, n);
    media_sheet_title(r, f, th, x, y, w, title, right[0] ? right : NULL);
    static media_list_mo_t mo;
    list_ctx_t lc = {st, 1 << 20};
    media_list_t l = {x + 12, y + media_sheet_title_h(), w - 24, lh, rh, gap, n, sel, top, con, (unsigned)st->kind};
    media_list_draw(ctx, r, &mo, &l, list_row, &lc);
}

static void seg_key(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int on, int foc,
                    const char *label) {
    const ui_metrics_t *m = ui_m();
    int kh = m->console ? 68 : 54, px = ui_value_px();
    char low[48]; kb_copy(low, sizeof(low), label);
    SDL_Color lc = kb_key(r, th, x, y, w, kh, on ? KEY_INV : KEY_ALPHA, foc);
    int lw = font_measure(f, low, px, FONT_SEMIBOLD);
    if (lw <= w - 20) font_draw_center(f, r, low, x + w / 2, kb_ty(y + kh / 2, px), px, FONT_SEMIBOLD, lc);
    else font_draw_ellipsis(f, r, low, x + 10, kb_ty(y + kh / 2, px), w - 20, px, FONT_SEMIBOLD, lc);
}

void media_sheet_render_display(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    int cur_disp = (int)media_display_mode_get(), cur_viz = (int)media_viz_style_get(), con = ui_console();
    /* modern: label 30 px + 54 px keys; console: label 36 px + 68 px keys, 20 px floor */
    const int w = con ? 800 : 720, x = (SCREEN_W - w) / 2, y = TOPBAR_H + 12, h = KB_CONTENT_H - 12 - y;   /* clear of both bands */
    const int band = con ? 128 : 110, ky = con ? 40 : 30, l1 = y + (con ? 88 : 76);
    kb_panel(r, th, x, y, w, h);
    media_sheet_title(r, f, th, x, y, w, "Display & visualiser", NULL);
    int cw = (w - 56 - 36) / 4;
    kb_section_label(r, f, th, x + 28, l1, w - 56, "Display mode", NULL);
    for (int i = 0; i < DISP_COUNT; ++i)
        seg_key(r, f, th, x + 28 + i * (cw + 12), l1 + ky, cw, cur_disp == i, st->disp_zone == 0 && st->disp_sel == i,
                media_display_mode_name((media_display_mode_t)i));
    char vcnt[32]; snprintf(vcnt, sizeof(vcnt), "%d / %d", st->viz_sel + 1, VIZ_COUNT);
    kb_section_label(r, f, th, x + 28, l1 + band, w - 56, "Visualiser style", vcnt);
    static int viz_first;   /* edge scrolling along the strip */
    int vis = VIZ_COUNT < 4 ? VIZ_COUNT : 4;
    ui_scroll_follow(&viz_first, st->viz_sel, vis, VIZ_COUNT);
    int start = viz_first;
    for (int slot = 0; slot < vis; ++slot) {
        int idx = start + slot;
        seg_key(r, f, th, x + 28 + slot * (cw + 12), l1 + band + ky, cw, cur_viz == idx,
                st->disp_zone == 1 && st->viz_sel == idx, media_viz_style_name((media_viz_style_t)idx));
    }
    int pv = (st->disp_zone == 1) ? st->viz_sel : cur_viz;
    char plbl[96], low[64];
    kb_copy(low, sizeof(low), media_viz_style_name((media_viz_style_t)pv));
    snprintf(plbl, sizeof(plbl), "Preview · %s", low);
    int py = l1 + 2 * band;
    kb_section_label(r, f, th, x + 28, py, w - 56, plbl, NULL);
    media_viz_render(r, x + 28, py + ky, w - 56, y + h - 28 - (py + ky), pv, media_session_status()->playing, th);
}
