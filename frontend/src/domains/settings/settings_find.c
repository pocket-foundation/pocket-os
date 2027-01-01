/* SPDX-License-Identifier: AGPL-3.0-only */
/* Two lists over all categories: "what you changed" (Y on the categories) and
 * find (X: the keyboard, then the hits). Both open a row where it lives. */
#include "domains/settings/settings_priv.h"
#include "domains/settings/settings_dots.h"
#include "core/empty_state.h"
#include "core/kb.h"
#include "core/osk.h"
#include "core/set_index.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define MAX_LINES 64

static set_line_t g_lines[MAX_LINES];
static int  g_n, g_sel, g_typing;
static char g_text[33];      /* what was searched */
static char g_live[33];      /* what the line under the keyboard counts */

static void load_changed(void) {
    int cat = -1;
    g_n = 0;
    for (int i = 0; i < set_row_count() && g_n < MAX_LINES; ++i) {
        const setting_item_t *it = set_row_at(i);
        if (!set_changed(it)) continue;
        g_lines[g_n++] = (set_line_t){it, it->cat != cat ? g_cat_names[it->cat] : NULL, NULL};
        cat = it->cat;
    }
    if (g_sel >= g_n) g_sel = g_n > 0 ? g_n - 1 : 0;
}

static void load_found(void) {
    int at[MAX_LINES];
    g_n = set_index_find(g_text, at, NULL, MAX_LINES);
    for (int i = 0; i < g_n; ++i) {
        const setting_item_t *it = set_row((set_id_t)set_index_at(at[i])->id);
        g_lines[i] = (set_line_t){it, NULL, g_cat_names[it->cat]};
    }
}

void settings_changed_open(void) { g_sel = 0; load_changed(); }

/* ---- the keyboard ---- */

static void count_line(void) {
    int at[MAX_LINES];
    char m[96] = "";
    snprintf(g_live, sizeof(g_live), "%s", osk_text());
    if (g_live[0]) {
        int n = set_index_find(g_live, at, NULL, MAX_LINES);
        if (n == 0) snprintf(m, sizeof(m), "No setting called that");
        else snprintf(m, sizeof(m), "%d %s \xC2\xB7 %s", n, n == 1 ? "setting" : "settings", set_index_at(at[0])->name);
    }
    osk_set_msg(m[0] ? m : NULL, 0);
}

void settings_find_open(void) {
    osk_cfg_t c = {"Find a setting", "Name or what it does", "Find", 0, (int)sizeof(g_text) - 1, 1, 0, NULL};
    osk_open_cfg(&c, g_text, NULL, 0);
    g_typing = 1;
    count_line();
}

int settings_find_typing(void) { return g_typing; }
const char *settings_find_text(void) { return g_text; }

static int type_action(input_action_t act) {
    osk_event_t ev = osk_action(act);
    if (ev == OSK_NONE) {
        if (strcmp(g_live, osk_text()) != 0) count_line();
        return 1;
    }
    if (ev == OSK_SUBMIT) { snprintf(g_text, sizeof(g_text), "%s", osk_text()); g_sel = 0; load_found(); }
    g_typing = 0;
    osk_reset();
    return ev == OSK_SUBMIT || g_n > 0;   /* cancelled with nothing listed: leave */
}

/* ---- both lists ---- */

static void forget(void) { g_n = 0; g_text[0] = '\0'; }   /* the next find starts empty */

int settings_list_on_action(app_ctx_t *ctx, input_action_t act, int changed) {
    if (g_typing) return type_action(act);
    if (act == ACT_BACK) { forget(); return 0; }
    if (act == ACT_CTX && !changed) { settings_find_open(); return 1; }
    if (g_n == 0) { if (act == ACT_CONFIRM && !changed) settings_find_open(); return 1; }
    if (ui_list_nav(act, &g_sel, g_n, 5)) return 1;
    if (act == ACT_CONFIRM) { settings_goto(g_lines[g_sel].it->id); forget(); return 2; }
    else if (act == ACT_CTX && changed && set_can_reset(g_lines[g_sel].it)) {
        set_to_factory(ctx, set_row(g_lines[g_sel].it->id));
        load_changed();
    }
    return 1;
}

const char *settings_list_hint(int changed) {
    if (g_typing) return osk_hint();
    if (!changed) return g_n ? "[A] Go to  [X] Find again  [B] Back" : "[A] Find again  [B] Back";
    if (g_n == 0) return "[B] Back";
    return set_can_reset(g_lines[g_sel].it) ? "[A] Go to  [X] Factory value  [B] Back" : "[A] Go to  [B] Back";
}

void settings_list_render(app_ctx_t *ctx, SDL_Renderer *r, int changed) {
    static set_list_t lists[2];
    if (changed) load_changed();   /* a page or a side switch may have changed one */
    if (g_typing) kb_focus_suppress(1);
    if (g_n > 0) settings_list_draw(ctx, r, &lists[changed], &lists[changed], g_lines, g_n, g_sel, ui_dots() ? 12 : 32, ui_dots() ? 1000 : 960, 1);
    if (changed && ui_dots()) settings_dots_head(ctx, r, "What you changed", g_sel + 1, g_n);
    else if (changed || g_text[0]) {
        char t[64];
        snprintf(t, sizeof(t), "No setting called \"%s\"", g_text);
        empty_state_t es = {changed ? PH_LIST : PH_SEARCH, changed ? "Nothing changed" : t,
                            changed ? "Every setting is at its factory value." : "Try a shorter word.", changed ? NULL : "Find again", NULL};
        int y = ui_content_top() + 12;
        empty_state_render(r, app_font(ctx), app_theme(ctx), 32, y, 960, ui_content_bot() - y - 8, &es);
    }
    if (!g_typing) return;
    kb_focus_suppress(0);
    osk_draw(ctx, r);
}
