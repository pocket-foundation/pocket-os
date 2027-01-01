/* SPDX-License-Identifier: AGPL-3.0-only */
/* Cheats screen drawing, both looks (docs/ux/cheats.md §3, §4, §9): band, tabs,
 * rows with a [tag] chip, toggle position + check + word, section labels, help
 * line and hint bar. Focus plate slides (MO_FOCUS), the list scrolls (MO_SCROLL). */
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_cheats.h"
#include "domains/games/games_cheats_priv.h"
#include "domains/games/games_ui.h"
#include "core/icons.h"
#include "core/sprite.h"
#include "core/osk.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

gc_lay_t gc_lay(void) {
    const ui_metrics_t *m = ui_m();
    if (!m->console) return (gc_lay_t){32, 960, 144, 648, 64, 8, 32, 20, 20, 16, 28, 16, 18, 664, 18};
    return (gc_lay_t){32, 960, 160, 590, m->row_h, 10, ui_px(40), 24, m->primary_px, ui_px(22),
                      ui_px(36), ui_px(20), ui_px(26), 610, ui_px(22)};
}

void gc_band(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *crumb, const char *meta, int accent) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int base = m->console ? 50 : 45, rx = SCREEN_W - 32;
    draw_rect(r, 0, 0, SCREEN_W, TOPBAR_H, th->band);
    if (meta && meta[0])
        rx -= font_draw_tnum_right(f, r, meta, rx, base - m->band_status_px, m->band_status_px, FONT_MEDIUM,
                                   accent ? th->accent_ink : th->muted) + 16;
    int x = 32 + font_draw_spaced(f, r, title, 32, base - m->band_title_px, m->band_title_px, FONT_SEMIBOLD, th->text, -0.9f) + 12;
    if (crumb && crumb[0])
        font_draw_ellipsis(f, r, crumb, x, base - m->band_crumb_px, rx - x - 8, m->band_crumb_px, FONT_MEDIUM, th->muted);
}

void gc_hintbar(app_ctx_t *ctx, SDL_Renderer *r, const char *hint, const char *meta) {
    if (ui_dots()) { gd_hints(ctx, r, hint, meta); return; }
    const theme_t *th = app_theme(ctx);
    const ui_metrics_t *m = ui_m();
    int top = SCREEN_H - HINTBAR_H, max_x = SCREEN_W - 32;
    draw_rect(r, 0, top, SCREEN_W, HINTBAR_H, th->bg);
    if (meta && meta[0])
        max_x -= font_draw_tnum_right(app_font(ctx), r, meta, SCREEN_W - 32, kb_ty(top + m->hintbar_h / 2, m->hint_meta_px),
                                      m->hint_meta_px, FONT_MEDIUM, th->muted) + 22;
    shell_draw_hints(ctx, r, 32, HINTS_Y, max_x, hint);
}

static int item_h(const gc_lay_t *L, int k) {
    int e = gc_entry_at(k);
    return (e >= 0 && cheat_store_get(e)->kind == CS_SECTION) ? L->sec_h : L->row_h;
}

/* Section text: made a sentence only when the file wrote it in all caps. */
static void section_text(const char *s, char *out, size_t cap) {
    int lower = 0;
    for (const char *p = s; *p; ++p) if (islower((unsigned char)*p)) { lower = 1; break; }
    if (lower) snprintf(out, cap, "%s", s); else kb_sentence(out, cap, s);
}

static void draw_cheat(app_ctx_t *ctx, SDL_Renderer *r, const gc_lay_t *L, const cs_entry_t *e, int y, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    int tw = kb_toggle_w(), thh = kb_toggle_h(), rx = L->x + L->w - L->pad;
    kb_toggle(r, th, rx - tw, y + (L->row_h - thh) / 2, e->on);
    int ww = font_draw_right(f, r, e->on ? "On" : "Off", rx - tw - 12, kb_ty(y + L->row_h / 2, L->word_px), L->word_px,
                             FONT_MEDIUM, fg);
    int x = L->x + L->pad, maxw = rx - tw - 12 - ww - 16 - x;
    int ty = y + L->row_h / 2 - (L->title_px + L->sub_px + 6) / 2;
    const char *d = e->desc;
    const char *rb = d[0] == '[' ? strchr(d, ']') : NULL;
    if (rb && rb - d < 24 && rb[1]) {   /* leading [tag] as a muted chip */
        char tag[24];
        snprintf(tag, sizeof(tag), "%.*s", (int)(rb - d - 1), d + 1);
        int inv = kb_row_focused(foc), cw = font_measure(f, tag, L->chip_px, FONT_MEDIUM) + 20;
        int cy = ty + L->title_px / 2 + 2;
        draw_rrect(r, x, cy - L->chip_h / 2, cw, L->chip_h, L->chip_h / 3, inv ? th->inv_muted : th->surface_2);
        font_draw(f, r, tag, x + 10, kb_ty(cy, L->chip_px), L->chip_px, FONT_MEDIUM, inv ? th->inv_fill : th->text);
        x += cw + 10; maxw -= cw + 10;
        d = rb + 1;
        while (*d == ' ') ++d;
    }
    font_draw_ellipsis(f, r, d, x, ty, maxw, L->title_px, FONT_MEDIUM, fg);
    char sub[160];
    const char *o = e->from == CS_FROM_MINE ? "Mine" : e->from == CS_FROM_SD ? "Your file" : cheat_store_db_on_card() ? "Cheat list" : "Built-in";
    if (cheat_store_opt(CSO_CODES)) snprintf(sub, sizeof(sub), "%s \xC2\xB7 %.120s", o, e->code);
    else snprintf(sub, sizeof(sub), "%s", o);
    font_draw_ellipsis(f, r, sub, L->x + L->pad, ty + L->title_px + 6, rx - tw - 28 - L->x - L->pad, L->sub_px, FONT_REGULAR, mu);
}

static void draw_add(app_ctx_t *ctx, SDL_Renderer *r, const gc_lay_t *L, int y, int foc) {
    const theme_t *th = app_theme(ctx);
    SDL_Color fg = kb_row_fg(th, foc);
    int cy = y + L->row_h / 2, s = L->title_px;
    icon_plus(r, L->x + L->pad + s / 2, cy, s, fg);
    font_draw(app_font(ctx), r, "Add a code", L->x + L->pad + s + 14, kb_ty(cy, L->title_px), L->title_px, FONT_MEDIUM, fg);
}

/* §4.7 empty states (title, body, focusable keys). */
static void draw_empty(app_ctx_t *ctx, SDL_Renderer *r, const gc_lay_t *L) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    char title[96] = "", body[200] = "";
    if (!cheat_store_supported()) {
        snprintf(title, sizeof(title), "This emulator can't use cheats");
        snprintf(body, sizeof(body), "The %s core doesn't support codes.",
                 g_gc.core[0] ? g_gc.core : "Running");
    } else if (!cheat_store_sys()[0]) {
        snprintf(title, sizeof(title), "No cheats here");
        snprintf(body, sizeof(body), "Arcade cores use their own cheat files.");
    } else if (g_gc.filter[0]) {
        snprintf(body, sizeof(body), "Nothing matches \xE2\x80\x9C%.60s\xE2\x80\x9D.", g_gc.filter);
    } else if (g_gc.tab == CT_ON) {
        snprintf(body, sizeof(body), "None on yet. Turn one on in all.");
    } else if (cheat_db_has(cheat_store_sys())) {
        snprintf(title, sizeof(title), "No cheats for this game");
        snprintf(body, sizeof(body), "Pick a cheat list by name, or add your own code.");
    } else {
        snprintf(title, sizeof(title), "No cheats for this game");
        snprintf(body, sizeof(body), "Add your own code, or copy a .cht file to SD1/cheats/%s/.", cheat_store_sys());
    }
    int y = L->list_y + 40;
    if (title[0]) { font_draw_center(f, r, title, SCREEN_W / 2, y, m->heading_px, FONT_SEMIBOLD, th->text); y += m->heading_px + 18; }
    if (font_measure(f, body, m->secondary_px, FONT_REGULAR) <= SCREEN_W - 240) {   /* one line: centred under the title */
        font_draw_center(f, r, body, SCREEN_W / 2, y, m->secondary_px, FONT_REGULAR, th->muted);
        y += m->secondary_px + 10;
    } else y = font_draw_wrapped(f, r, body, 120, y, SCREEN_W - 240, m->secondary_px, m->secondary_px + 10, FONT_REGULAR, th->muted);
    if (g_gc.tab != CT_ALL || cheat_store_count() > 0) return;
    int kh = m->key_h, gap = 24, tot = 0, w[2] = {0, 0};
    for (int k = 0; k < g_gc.nvis; ++k) { w[k] = font_measure(f, gc_entry_at(k) == CK_PICK ? "Pick a list" : "Add a code", m->key_px, FONT_SEMIBOLD) + 64; tot += w[k] + (k ? gap : 0); }
    int x = SCREEN_W / 2 - tot / 2;
    for (int k = 0; k < g_gc.nvis && k < 2; ++k) {
        SDL_Color lg = kb_key(r, th, x, y + 28, w[k], kh, KEY_ALPHA, g_gc.sel == k);
        font_draw_center(f, r, gc_entry_at(k) == CK_PICK ? "Pick a list" : "Add a code", x + w[k] / 2,
                         kb_ty(y + 28 + kh / 2, m->key_px), m->key_px, FONT_SEMIBOLD, lg);
        x += w[k] + gap;
    }
}

static void help_line(app_ctx_t *ctx, SDL_Renderer *r, const gc_lay_t *L) {
    char h[200] = "";
    int e = gc_entry_at(g_gc.sel);
    const cs_entry_t *c = cheat_store_get(e);
    if (e == CK_ADD) snprintf(h, sizeof(h), "Add a code you found yourself. It stays when the cheat file changes.");
    else if (c && c->kind == CS_CHEAT) {   /* never the code itself: "show codes in the list" is for that */
        int room = L->w - 2 * L->pad - kb_toggle_w() - 28 - font_measure(app_font(ctx), "Off", L->word_px, FONT_MEDIUM);
        if (font_measure(app_font(ctx), c->desc, L->title_px, FONT_MEDIUM) > room) snprintf(h, sizeof(h), "%s", c->desc);   /* cut in its row: whole here */
        else if (c->from == CS_FROM_MINE) snprintf(h, sizeof(h), "Your own cheat. Y edits or deletes it.");
        else snprintf(h, sizeof(h), "Cheats that are on work when you go back to the game.");
    }
    if (h[0]) font_draw_ellipsis(app_font(ctx), r, h, L->x, L->help_y, L->w, L->help_px, FONT_REGULAR, app_theme(ctx)->muted);
}

/* The filter box above the list: a row that reads as a text field (search glyph,
 * the filter or a muted placeholder). A on it opens the keyboard; Up from the
 * first row reaches it. */
static void draw_filter(app_ctx_t *ctx, SDL_Renderer *r, const gc_lay_t *L, int y, int h) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int foc = g_gc.fld, px = L->sub_px, cy = y + h / 2;
    kb_row(r, th, L->x, y, L->w, h, foc);
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    sprite_icon(r, ICON_SEARCH, px + 2, L->x + 20 + px / 2, cy, g_gc.filter[0] ? fg : mu);
    int tx = L->x + 32 + px;
    const char *t = g_gc.filter[0] ? g_gc.filter : "Filter cheats";
    font_draw_ellipsis(f, r, t, tx, kb_ty(cy, px), L->w - (tx - L->x) - 20, px, FONT_MEDIUM, g_gc.filter[0] ? fg : mu);
}

void gc_draw_list(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { gc_dots_list(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    gc_lay_t L = gc_lay();
    int fh = 0;   /* filter box: only when there is something to filter */
    if (cheat_store_count() > 0) {
        fh = ui_console() ? ui_px(52) : 48;
        draw_filter(ctx, r, &L, L.list_y - 4, fh);
        L.list_y += fh + L.gap + 4;
    }
    draw_rect(r, 0, TOPBAR_H, SCREEN_W, SCREEN_H - TOPBAR_H, th->bg);
    char crumb[160], meta[24] = "", t0[24], t1[24], t2[24], right[120] = "";
    int on = cheat_store_on_count();
    snprintf(crumb, sizeof(crumb), "Paused \xC2\xB7 %.140s", g_gc.title);
    snprintf(meta, sizeof(meta), "%d on", on);
    gc_band(ctx, r, "Cheats", crumb, meta, on > 0);
    snprintf(t0, sizeof(t0), "All %d", cheat_store_file_count() + cheat_store_mine_count());
    snprintf(t1, sizeof(t1), "On %d", on);
    snprintf(t2, sizeof(t2), "Mine %d", cheat_store_mine_count());
    const char *tabs[3] = {t0, t1, t2};
    int n = 0;
    for (int k = 0; k < g_gc.nvis; ++k) n += gc_entry_at(k) >= 0 && cheat_store_get(gc_entry_at(k))->kind == CS_CHEAT;
    if (g_gc.filter[0]) snprintf(right, sizeof(right), "\xE2\x80\x9C%.40s\xE2\x80\x9D \xC2\xB7 %d found", g_gc.filter, n);
    else if (g_gc.tab == CT_ALL && cheat_store_total() > cheat_store_count())
        snprintf(right, sizeof(right), "Showing %d of %d", cheat_store_count(), cheat_store_total());
    kb_tabs(r, f, th, L.x, KB_TABS_Y, L.w, tabs, 3, g_gc.tab, right);

    int has_rows = 0;
    for (int k = 0; k < g_gc.nvis; ++k) has_rows |= gc_entry_at(k) >= 0 || gc_entry_at(k) == CK_ADD;
    if (!has_rows || (g_gc.tab == CT_ALL && cheat_store_count() == 0)) { draw_empty(ctx, r, &L); return; }

    /* item tops, scroll target keeps the focused row inside the list box */
    static int scroll_t;
    int ytop = 0, sel_y = 0, sel_h = L.row_h, total = 0;
    for (int k = 0; k < g_gc.nvis; ++k) {
        int h = item_h(&L, k);
        if (k == g_gc.sel) { sel_y = ytop; sel_h = h; }
        ytop += h + L.gap;
    }
    total = ytop - L.gap;
    int box = L.list_bot - L.list_y;
    if (!g_gc.scroll.init) scroll_t = 0;
    if (sel_y < scroll_t) scroll_t = sel_y;
    if (sel_y + sel_h > scroll_t + box) scroll_t = sel_y + sel_h - box;
    if (scroll_t > total - box) scroll_t = total - box;
    if (scroll_t < 0) scroll_t = 0;
    if (g_gc.sel == 0) scroll_t = 0;
    static int last = -1;   /* held D-pad: jump, don't chain springs (GM-15) */
    if (!g_gc.scroll.init) last = -1;
    if (gui_slide_hold(&g_gc.slide, &g_gc.scroll, &last, g_gc.sel, 0) && g_gc.scroll.init) motion_set(&g_gc.scroll, (float)scroll_t);
    int sy = motion_follow(&g_gc.scroll, scroll_t, MO_SCROLL);

    SDL_Rect clip = {0, L.list_y - 6, SCREEN_W, box + 12};
    SDL_RenderSetClipRect(r, &clip);
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1) kb_focus_slide_dy(r, th, &g_gc.slide, L.x, L.list_y + sel_y, L.w, sel_h, -sy);   /* rides the scroll */
        ytop = 0;
        for (int k = 0; k < g_gc.nvis; ++k) {
            int h = item_h(&L, k), y = L.list_y + ytop - sy, e = gc_entry_at(k);
            ytop += h + L.gap;
            if (y + h < L.list_y - 6 || y > L.list_bot + 6) continue;
            const cs_entry_t *c = cheat_store_get(e);
            if (c && c->kind == CS_SECTION) {
                if (pass == 1) {
                    char s[CS_DESC];
                    section_text(c->desc, s, sizeof(s));
                    font_draw_ellipsis(f, r, s, L.x + 4, kb_ty(y + h / 2 + 4, ui_m()->section_px), L.w - 8,
                                       ui_m()->section_px, FONT_MEDIUM, th->muted);
                }
                continue;
            }
            if (pass == 0) { kb_row(r, th, L.x, y, L.w, h, 0); continue; }
            if (e == CK_ADD) draw_add(ctx, r, &L, y, k == g_gc.sel);
            else if (c) draw_cheat(ctx, r, &L, c, y, k == g_gc.sel);
        }
    }
    SDL_RenderSetClipRect(r, NULL);
    help_line(ctx, r, &L);
}

void games_cheats_render(app_ctx_t *ctx, SDL_Renderer *r) {
    static char meta[32];
    meta[0] = '\0';
    if (g_gc.mode == CM_PICKER || g_gc.mode == CM_PICK_OSK) {
        gc_picker_draw(ctx, r);
    } else if (g_gc.mode == CM_FORM) {
        gc_form_draw(ctx, r);
    } else {
        int over = g_gc.mode != CM_LIST;
        if (over) kb_focus_suppress(1);
        gc_draw_list(ctx, r);
        if (over) kb_focus_suppress(0);
        if (g_gc.mode == CM_SHEET) gc_sheet_draw(ctx, r);
        else if (g_gc.mode == CM_WARN) gc_warn_draw(ctx, r);
        else if (g_gc.mode == CM_SEARCH) osk_draw(ctx, r);
        int pos = 0, tot = 0;
        for (int k = 0; k < g_gc.nvis; ++k) {
            int e = gc_entry_at(k);
            if (e >= 0 && cheat_store_get(e)->kind != CS_CHEAT) continue;
            ++tot;
            if (k <= g_gc.sel) pos = tot;
        }
        if (tot > 0 && g_gc.mode == CM_LIST) snprintf(meta, sizeof(meta), ui_dots() ? "%d of %d" : "%d / %d", pos, tot);
    }
    if (g_gc.mode != CM_PICKER && g_gc.mode != CM_PICK_OSK && g_gc.mode != CM_FORM) gc_hintbar(ctx, r, games_cheats_hint(), meta);
}
