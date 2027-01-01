/* SPDX-License-Identifier: AGPL-3.0-only */
/* Cheats screen: list model and input (docs/ux/cheats.md §3.3). Toggles apply
 * at once (retroarch_apply_cheats); the state file is written when the screen
 * closes, never per toggle. */
#include "domains/games/games_cheats.h"
#include "domains/games/games_cheats_priv.h"
#include "domains/games/games_state.h"
#include "domains/games/retroarch.h"
#include "core/osk.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

gc_t g_gc;

void games_cheats_new_session(void) {
    memset(&g_gc, 0, sizeof(g_gc));
}

static int has_sub(const char *hay, const char *needle) {
    size_t n = strlen(needle);
    if (!n) return 1;
    for (const char *h = hay; *h; ++h) {
        size_t i = 0;
        while (i < n && h[i] && tolower((unsigned char)h[i]) == tolower((unsigned char)needle[i])) ++i;
        if (i == n) return 1;
    }
    return 0;
}

void gc_rebuild(void) {
    int n = 0, cnt = cheat_store_count();
    const char *flt = g_gc.filter;
    for (int i = 0; i < cnt; ++i) {
        const cs_entry_t *e = cheat_store_get(i);
        if (e->kind == CS_SECTION && (g_gc.tab != CT_ALL || flt[0])) continue;
        if (g_gc.tab == CT_ON && !e->on) continue;
        if (g_gc.tab == CT_MINE && e->from != CS_FROM_MINE) continue;
        if (e->kind == CS_CHEAT && !has_sub(e->desc, flt)) continue;
        g_gc.vis[n++] = i;
    }
    if (g_gc.tab == CT_MINE && cheat_store_sys()[0] && cheat_store_supported()) g_gc.vis[n++] = CK_ADD;
    if (g_gc.tab == CT_ALL && cnt == 0 && cheat_store_supported() && cheat_store_sys()[0]) {   /* empty-state keys */
        if (cheat_db_has(cheat_store_sys())) g_gc.vis[n++] = CK_PICK;
        g_gc.vis[n++] = CK_ADD;
    }
    g_gc.nvis = n;
    if (g_gc.sel >= n) g_gc.sel = n - 1;
    if (g_gc.sel < 0) g_gc.sel = 0;
    /* never rest on a section label */
    for (int k = g_gc.sel; k < n; ++k) if (gc_entry_at(k) < 0 || cheat_store_get(gc_entry_at(k))->kind == CS_CHEAT) { g_gc.sel = k; return; }
    for (int k = g_gc.sel; k >= 0; --k) if (gc_entry_at(k) < 0 || cheat_store_get(gc_entry_at(k))->kind == CS_CHEAT) { g_gc.sel = k; return; }
}

int gc_entry_at(int i) { return (i >= 0 && i < g_gc.nvis) ? g_gc.vis[i] : CK_ADD - 10; }

static int focusable(int i) {
    int e = gc_entry_at(i);
    if (e == CK_ADD || e == CK_PICK) return 1;
    const cs_entry_t *c = cheat_store_get(e);
    return c && c->kind == CS_CHEAT;
}

void gc_focus_entry(int entry) {
    gc_rebuild();
    for (int k = 0; k < g_gc.nvis; ++k) if (g_gc.vis[k] == entry) { g_gc.sel = k; return; }
}

void games_cheats_open(const char *game_title, const char *core_name) {
    cheat_store_ensure();
    snprintf(g_gc.title, sizeof(g_gc.title), "%s", game_title ? game_title : "");
    snprintf(g_gc.core, sizeof(g_gc.core), "%s", core_name ? core_name : "");
    g_gc.mode = CM_LIST; g_gc.tab = CT_ALL; g_gc.sel = 0; g_gc.fld = 0; g_gc.nundo = 0;
    g_gc.filter[0] = '\0'; g_gc.filter_on = 0;
    kb_slide_jump(&g_gc.slide);
    g_gc.scroll.init = 0;
    gc_rebuild();
    char v[48];
    cheat_store_value(v, sizeof(v));
    if (strcmp(v, "Pick a match") == 0) gc_picker_open(0);   /* §4.5: several candidates, none picked */
}

/* "before cheats": one extra state, written once per session before the first cheat (§5.2). */
void gc_turn_on(int entry) {
    if (!g_gc.before_done && cheat_store_on_count() == 0) { g_gc.before_done = 1; games_state_save(GST_CHEATS); }
    cheat_store_set_on(entry, 1);
    retroarch_apply_cheats();
}

void gc_toggle(app_ctx_t *ctx, int entry, int on) {
    const cs_entry_t *e = cheat_store_get(entry);
    if (!e || e->kind != CS_CHEAT || e->on == (on != 0)) return;
    if (on && cheat_store_on_count() == 0 && !g_gc.warned && cheat_store_opt(CSO_ASK) && cheat_store_opt(CSO_WARN)) {
        gc_warn_open(entry);
        return;
    }
    if (on) gc_turn_on(entry);
    else { cheat_store_set_on(entry, 0); retroarch_apply_cheats(); }
    g_gc.nundo = 0;
    if (g_gc.tab == CT_ON) gc_rebuild();
    (void)ctx;
}

static void move(int d) {
    if (g_gc.fld) { if (d > 0) g_gc.fld = 0; return; }   /* Down from the filter box: the first row */
    for (int k = g_gc.sel + d; k >= 0 && k < g_gc.nvis; k += d) if (focusable(k)) { g_gc.sel = k; return; }
    if (d < 0 && cheat_store_count()) g_gc.fld = 1;      /* Up from the first row: the filter box */
}

static void open_search(void) {
    osk_cfg_t c = {.title = "Filter cheats", .placeholder = "Lives, items, \xE2\x80\xA6", .submit = "Done", .maxlen = 60, .allow_empty = 1};
    osk_open_cfg(&c, g_gc.filter, "", 0);
    g_gc.mode = CM_SEARCH;
}

static void page(int d) {
    g_gc.fld = 0;
    const ui_metrics_t *m = ui_m();
    int rows = ui_dots() ? gc_dots_page() : ui_rows_fit(m->console ? 430 : 504, m->row_h, m->row_gap);
    for (int i = 0; i < rows; ++i) move(d);
}

static void set_tab(int t) {
    g_gc.tab = (t + 3) % 3;
    g_gc.sel = 0; g_gc.fld = 0;
    kb_slide_jump(&g_gc.slide);
    g_gc.scroll.init = 0;
    gc_rebuild();
}

static void search_update(void) {
    snprintf(g_gc.filter, sizeof(g_gc.filter), "%s", osk_text());
    g_gc.sel = 0;
    gc_rebuild();
    int n = 0;
    for (int k = 0; k < g_gc.nvis; ++k) n += gc_entry_at(k) >= 0;
    char m[48];
    if (g_gc.filter[0]) snprintf(m, sizeof(m), "%d found", n);
    osk_set_msg(g_gc.filter[0] ? m : NULL, g_gc.filter[0] && n == 0);
}

static void leave(void) { cheat_store_save_state(); osk_reset(); cheat_db_search_end(); }

int games_cheats_on_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_QUICK) { leave(); g_gc.mode = CM_LIST; return 2; }   /* MENU: straight back to the game */
    switch (g_gc.mode) {
    case CM_SHEET: gc_sheet_action(ctx, act); return 0;
    case CM_WARN:  gc_warn_action(ctx, act); return 0;
    case CM_PICKER: case CM_PICK_OSK: gc_picker_action(ctx, act); return 0;
    case CM_FORM:  gc_form_action(ctx, act); return 0;
    case CM_SEARCH: {
        osk_event_t ev = osk_action(act);
        if (ev == OSK_CANCEL) { osk_reset(); g_gc.filter[0] = '\0'; g_gc.filter_on = 0; g_gc.mode = CM_LIST; gc_rebuild(); }
        else if (ev == OSK_SUBMIT) { search_update(); osk_reset(); g_gc.filter_on = g_gc.filter[0] != '\0'; g_gc.mode = CM_LIST; }
        else search_update();
        return 0;
    }
    default: break;
    }
    int e = gc_entry_at(g_gc.sel);
    int empty_keys = g_gc.tab == CT_ALL && cheat_store_count() == 0;
    switch (act) {
    case ACT_UP:    if (!empty_keys) move(-1); break;
    case ACT_DOWN:  if (!empty_keys) move(+1); break;
    case ACT_L2:    page(-1); break;
    case ACT_R2:    page(+1); break;
    case ACT_L1:    set_tab(g_gc.tab - 1); break;
    case ACT_R1:    set_tab(g_gc.tab + 1); break;
    case ACT_LEFT: case ACT_RIGHT:
        if (empty_keys) move(act == ACT_RIGHT ? 1 : -1);
        else if (e >= 0 && !g_gc.fld) gc_toggle(ctx, e, act == ACT_RIGHT);
        break;
    case ACT_CONFIRM:
        if (g_gc.fld) open_search();
        else if (e == CK_ADD) gc_form_open(-1);
        else if (e == CK_PICK) gc_picker_open(0);
        else if (e >= 0) gc_toggle(ctx, e, !cheat_store_get(e)->on);
        break;
    case ACT_CTX:
        if (g_gc.filter_on) { g_gc.filter[0] = '\0'; g_gc.filter_on = 0; gc_rebuild(); break; }
        if (!cheat_store_count()) break;
        open_search();
        break;
    case ACT_SEC:
        if (cheat_store_supported() && cheat_store_sys()[0]) gc_sheet_open();
        break;
    case ACT_BACK:
        if (g_gc.filter_on) { g_gc.filter[0] = '\0'; g_gc.filter_on = 0; gc_rebuild(); break; }
        leave();
        return 1;
    default: break;
    }
    return 0;
}

const char *games_cheats_hint(void) {
    static char h[128];
    if (g_gc.mode == CM_SEARCH) return osk_hint();
    if (g_gc.mode == CM_SHEET) return gc_sheet_hint();
    if (g_gc.mode == CM_WARN) return "[A] Choose  [B] Cancel";
    if (g_gc.mode == CM_PICKER || g_gc.mode == CM_PICK_OSK) return gc_picker_hint();
    if (g_gc.mode == CM_FORM) return gc_form_hint();
    int e = gc_entry_at(g_gc.sel);
    if (g_gc.fld) return g_gc.filter_on ? "[A] Edit Filter  [X] Clear  [B] Back" : "[A] Type Filter  [B] Back";
    if (e == CK_ADD) return "[A] Add  [B] Back";
    if (e == CK_PICK) return "[A] Choose  [B] Back";
    if (e < 0) return cheat_store_supported() && cheat_store_sys()[0] ? "[Y] Options  [B] Back" : "[B] Back";
    snprintf(h, sizeof(h), "[A] %s  [X] %s  [Y] Options  [B] Back", cheat_store_get(e)->on ? "Turn Off" : "Turn On",
             g_gc.filter_on ? "Clear Filter" : "Filter");
    return h;
}
