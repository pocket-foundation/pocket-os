/* SPDX-License-Identifier: AGPL-3.0-only */
/* Match picker (docs/ux/cheats.md §4.5): the built-in files that share the
 * game's title key (or close word matches), a live search by name over the
 * system's index, and "no cheat file". A pick is remembered in the state file. */
#include "domains/games/games_cheats_priv.h"
#include "domains/games/retroarch.h"
#include "domains/games/games_ui.h"
#include "core/ui.h"
#include "core/icons.h"
#include "core/osk.h"

#include <stdio.h>
#include <string.h>

static kb_slide_t g_slide;
static motion_t   g_scroll;
static int        g_top;

static int has_search(void) { return cheat_db_has(cheat_store_sys()); }
static int items(void) { return g_gc.pk_n + has_search() + 1; }

static void load_cands(void) {
    const cdb_row_t *rows;
    int n = cheat_store_cands(&rows);
    if (n > GC_PICK_MAX) n = GC_PICK_MAX;
    memcpy(g_gc.pk_rows, rows, (size_t)n * sizeof(*rows));
    g_gc.pk_n = n;
    g_gc.pk_region = cheat_store_other_region();
    g_gc.pk_search = 0;
}

void gc_picker_open(int from_sheet) {
    load_cands();
    g_gc.pk_sel = 0; g_gc.pk_from_sheet = from_sheet; g_gc.pk_query[0] = '\0';
    g_gc.mode = CM_PICKER;
    g_top = 0;
    kb_slide_jump(&g_slide);
    g_scroll.init = 0;
}

static void close_picker(void) { cheat_db_search_end(); osk_reset(); g_gc.mode = CM_LIST; g_gc.sel = 0; gc_rebuild(); }

static void search_live(void) {
    snprintf(g_gc.pk_query, sizeof(g_gc.pk_query), "%s", osk_text());
    g_gc.pk_n = g_gc.pk_query[0] ? cheat_db_search(cheat_store_sys(), g_gc.pk_query, g_gc.pk_rows, GC_PICK_MAX) : 0;
    g_gc.pk_search = 1;
    g_gc.pk_sel = 0;
    char m[48];
    snprintf(m, sizeof(m), g_gc.pk_n >= GC_PICK_MAX ? "%d+ found" : "%d found", g_gc.pk_n);
    osk_set_msg(g_gc.pk_query[0] ? m : NULL, g_gc.pk_query[0] && g_gc.pk_n == 0);
}

static void open_search(void) {
    char title[64];
    snprintf(title, sizeof(title), "Search %s cheat lists", cheat_store_sys());
    osk_cfg_t c = {.title = title, .placeholder = "The game's name", .submit = "Search", .maxlen = 60, .allow_empty = 1};
    osk_open_cfg(&c, g_gc.pk_query, "", 0);
    g_gc.mode = CM_PICK_OSK;
}

int gc_picker_action(app_ctx_t *ctx, input_action_t act) {
    if (g_gc.mode == CM_PICK_OSK) {
        osk_event_t ev = osk_action(act);
        if (ev == OSK_NONE) { search_live(); return 0; }
        if (ev == OSK_SUBMIT) search_live();
        else if (!g_gc.pk_n) load_cands();
        osk_reset();
        g_gc.mode = CM_PICKER;
        g_top = 0; g_scroll.init = 0; kb_slide_jump(&g_slide);
        return 0;
    }
    int n = items(), s = g_gc.pk_sel;
    if (ui_list_nav(act, &g_gc.pk_sel, n, 4)) return 0;
    switch (act) {
    case ACT_CTX:  if (has_search()) open_search(); break;
    case ACT_BACK: close_picker(); break;
    case ACT_CONFIRM: {
        char m[CDB_NAME + 16];
        if (s < g_gc.pk_n) {
            cheat_store_pick(g_gc.pk_rows[s].name);
            snprintf(m, sizeof(m), "Using %s", g_gc.pk_rows[s].name);
        } else if (s == g_gc.pk_n && has_search()) { open_search(); break; }
        else { cheat_store_pick(NULL); snprintf(m, sizeof(m), "No cheat file"); }
        g_gc.nundo = 0;   /* its indexes belong to the old list */
        retroarch_apply_cheats();
        shell_toast(ctx, m, 0);
        close_picker();
        break;
    }
    default: break;
    }
    return 0;
}

const char *gc_picker_hint(void) {
    if (g_gc.mode == CM_PICK_OSK) return osk_hint();
    if (g_gc.pk_sel == g_gc.pk_n && has_search()) return "[A] Search  [B] Back";
    return has_search() ? "[A] Use This  [X] Search  [B] Back" : "[A] Use This  [B] Back";
}

void gc_picker_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    const gc_lay_t L = gc_lay();
    int over = g_gc.mode == CM_PICK_OSK;
    if (over) kb_focus_suppress(1);
    draw_rect(r, 0, TOPBAR_H, SCREEN_W, SCREEN_H - TOPBAR_H, th->bg);
    char crumb[220], body[160];
    snprintf(crumb, sizeof(crumb), "\xE2\x80\xBA pick a cheat file \xC2\xB7 paused \xC2\xB7 %.150s", cheat_store_stem());
    gc_band(ctx, r, "Cheats", crumb, NULL, 0);
    int close = g_gc.pk_n > 0 && g_gc.pk_rows[0].close;
    if (g_gc.pk_search && g_gc.pk_n) snprintf(body, sizeof(body), "%d found for \xE2\x80\x9C%.60s\xE2\x80\x9D.", g_gc.pk_n, g_gc.pk_query);
    else if (g_gc.pk_search) snprintf(body, sizeof(body), "Nothing matches \xE2\x80\x9C%.60s\xE2\x80\x9D.", g_gc.pk_query);
    else if (!g_gc.pk_n) snprintf(body, sizeof(body), has_search() ? "No close matches. Search by name, or add your own code." : "There is no built-in cheat list for this system.");
    else if (close && g_gc.pk_region) snprintf(body, sizeof(body), "Your game is the %s version. These are for other versions and may not work.", g_gc.pk_region);
    else if (close) snprintf(body, sizeof(body), "No exact match. These come close.");
    else snprintf(body, sizeof(body), g_gc.pk_n > 1 ? "We found more than one cheat list for this game." : "The cheat list we found for this game.");
    if (ui_dots()) {
        gc_dots_picker(ctx, r, has_search(), body);
        if (over) kb_focus_suppress(0);
        snprintf(crumb, sizeof(crumb), "%d of %d", g_gc.pk_sel + 1, items());
        gc_hintbar(ctx, r, gc_picker_hint(), over ? NULL : crumb);
        if (over) osk_draw(ctx, r);
        return;
    }
    font_draw_ellipsis(f, r, body, L.x, kb_ty(KB_TABS_Y + m->tabs_h / 2, m->secondary_px), L.w, m->secondary_px, FONT_REGULAR, th->muted);

    int n = items(), pitch = L.row_h + L.gap, box = L.list_bot - L.list_y + 40, vis = ui_rows_fit(box, L.row_h, L.gap);
    if (g_gc.pk_sel < g_top) g_top = g_gc.pk_sel;
    if (g_gc.pk_sel >= g_top + vis) g_top = g_gc.pk_sel - vis + 1;
    static int last = -1;   /* held D-pad: jump, don't chain springs (GM-15) */
    if (gui_slide_hold(&g_slide, &g_scroll, &last, g_gc.pk_sel, n > 2 ? n - 1 : 0) && g_scroll.init) motion_set(&g_scroll, (float)(g_top * pitch));
    int sy = motion_follow(&g_scroll, g_top * pitch, MO_SCROLL);
    SDL_Rect clip = {0, L.list_y - 6, SCREEN_W, box + 12};
    SDL_RenderSetClipRect(r, &clip);
    for (int i = 0; i < n; ++i) kb_row(r, th, L.x, L.list_y + i * pitch - sy, L.w, L.row_h, 0);
    kb_focus_slide_dy(r, th, &g_slide, L.x, L.list_y + g_gc.pk_sel * pitch, L.w, L.row_h, -sy);   /* rides the scroll */
    for (int i = 0; i < n; ++i) {
        int y = L.list_y + i * pitch - sy, foc = i == g_gc.pk_sel, cy = y + L.row_h / 2;
        if (y + L.row_h < L.list_y - 6 || y > L.list_y + box + 6) continue;
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        int x = L.x + L.pad, right = L.x + L.w - L.pad;
        if (i < g_gc.pk_n) {
            const cdb_row_t *c = &g_gc.pk_rows[i];
            char cnt[24];
            snprintf(cnt, sizeof(cnt), c->count == 1 ? "1 cheat" : "%d cheats", c->count);
            icon_chevron_right(r, right - 6, cy, m->console ? 14 : 10, mu);
            right -= 28 + font_draw_tnum_right(f, r, cnt, right - 28, kb_ty(cy, L.sub_px), L.sub_px, FONT_MEDIUM, mu) + 16;
            if (c->close) {
                int ty = cy - (L.title_px + L.sub_px + 6) / 2;
                font_draw_ellipsis(f, r, c->name, x, ty, right - x, L.title_px, FONT_MEDIUM, fg);
                font_draw(f, r, "Close match", x, ty + L.title_px + 6, L.sub_px, FONT_REGULAR, mu);
            } else font_draw_ellipsis(f, r, c->name, x, kb_ty(cy, L.title_px), right - x, L.title_px, FONT_MEDIUM, fg);
        } else {
            int search = i == g_gc.pk_n && has_search();
            if (search) icon_chevron_right(r, right - 6, cy, m->console ? 14 : 10, mu);
            font_draw(f, r, search ? "Search by name" : "No cheat file", x, kb_ty(cy, L.title_px), L.title_px, FONT_MEDIUM, fg);
        }
    }
    SDL_RenderSetClipRect(r, NULL);
    if (over) kb_focus_suppress(0);
    char meta[32];
    snprintf(meta, sizeof(meta), "%d / %d", g_gc.pk_sel + 1, n);
    gc_hintbar(ctx, r, gc_picker_hint(), g_gc.mode == CM_PICKER ? meta : NULL);
    if (g_gc.mode == CM_PICK_OSK) osk_draw(ctx, r);
}
