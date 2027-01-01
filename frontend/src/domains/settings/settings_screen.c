/* SPDX-License-Identifier: AGPL-3.0-only */
/* The settings screen: categories, the rows of one, "what you changed" and find,
 * with the same buttons in both interfaces. Panels (wi-fi, time, mapping...)
 * and the choice sheet come first when one is open. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_screen.h"
#include "domains/settings/settings_priv.h"
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_usb.h"
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/settings_dots.h"
#include "domains/settings/settings_sys.h"

#include "core/kb.h"
#include "core/open_request.h"
#include "core/page_move.h"
#include "core/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { V_HOME = 0, V_ROWS, V_CHANGED, V_FIND };
static int g_view = V_HOME;
static int g_cat = 0;
static int g_row[SET_CAT_COUNT];

static setting_item_t *focused(void) { return set_cat_item(g_cat, g_row[g_cat]); }

void settings_goto(set_id_t id) {
    const setting_item_t *it = set_row(id);
    if (!it) return;
    g_cat = it->cat;
    g_row[g_cat] = set_row_place(it);
    g_view = V_ROWS;
}

static void on_enter(app_ctx_t *ctx, domain_id_t from) {
    (void)from;
    g_view = V_HOME;
    settings_ssh_pass_close();
    set_sync();
    settings_sys_sync();
    char req[16];   /* files and search name what they want (domains can't call each other) */
    if (!open_request_take(DOMAIN_SETTINGS, req, sizeof(req), NULL, 0)) return;
    if (!strcmp(req, "wifi")) settings_open_wifi(ctx);
    else if (!strcmp(req, "achv")) settings_goto(SID_ACHV);
    else if (!strncmp(req, "row:", 4)) settings_goto((set_id_t)atoi(req + 4));   /* core/set_index.h */
}

static void home_action(app_ctx_t *ctx, input_action_t act) {
    int con = ui_console();
    switch (act) {
    case ACT_BACK:    shell_back(ctx); return;
    case ACT_CTX:     g_view = V_FIND; settings_find_open(); return;
    case ACT_SEC:     g_view = V_CHANGED; settings_changed_open(); return;
    case ACT_CONFIRM: g_view = V_ROWS; return;
    case ACT_L1:      g_cat = (g_cat + SET_CAT_COUNT - 1) % SET_CAT_COUNT; return;
    case ACT_R1:      g_cat = (g_cat + 1) % SET_CAT_COUNT; return;
    default: break;
    }
    if (con) {   /* tiles, three in a row */
        if (act == ACT_UP && g_cat >= 3) g_cat -= 3;
        if (act == ACT_DOWN && g_cat + 3 < SET_CAT_COUNT) g_cat += 3;
        if (act == ACT_LEFT && g_cat % 3 > 0) --g_cat;
        if (act == ACT_RIGHT && g_cat % 3 < 2) ++g_cat;
        return;
    }
    if (act == ACT_UP) g_cat = (g_cat + SET_CAT_COUNT - 1) % SET_CAT_COUNT;
    if (act == ACT_DOWN) g_cat = (g_cat + 1) % SET_CAT_COUNT;
    if (act == ACT_RIGHT) g_view = V_ROWS;
}

static void rows_action(app_ctx_t *ctx, input_action_t act) {
    int *row = &g_row[g_cat];
    setting_item_t *it = focused();
    switch (act) {
    case ACT_BACK:  g_view = V_HOME; break;
    case ACT_L1:    g_cat = (g_cat + SET_CAT_COUNT - 1) % SET_CAT_COUNT; break;
    case ACT_R1:    g_cat = (g_cat + 1) % SET_CAT_COUNT; break;
    case ACT_UP:    if (*row > 0) --*row; break;
    case ACT_DOWN:  if (*row < set_cat_rows(g_cat) - 1) ++*row; break;
    case ACT_LEFT:  set_step(ctx, it, -1); break;
    case ACT_RIGHT: set_step(ctx, it, +1); break;
    case ACT_CTX:   set_to_factory(ctx, it); break;
    case ACT_CONFIRM:
        if (set_is_inert(it)) break;
        if (it->kind == KIND_CHOICE) settings_choice_open(it);
        else set_press(ctx, it);
        break;
    default: break;
    }
}

static void on_action(app_ctx_t *ctx, input_action_t act) {
    if (settings_usb_is_open()) { settings_usb_on_action(ctx, act); return; }
    if (settings_ssh_pass_is_open()) { settings_ssh_pass_on_action(ctx, act); return; }
    if (settings_net_is_open()) { settings_net_on_action(ctx, act); return; }
    if (settings_time_is_open()) { settings_time_on_action(ctx, act); return; }
    if (settings_ctrl_is_open()) { settings_ctrl_on_action(ctx, act); return; }
    if (settings_sys_is_open()) { settings_sys_on_action(ctx, act); return; }
    if (settings_choice_is_open()) { settings_choice_on_action(ctx, act); return; }
    if (ui_dots() && (g_view == V_HOME || g_view == V_ROWS)) {
        int was = g_view, cat = g_cat;
        if (was == V_HOME) home_action(ctx, act); else rows_action(ctx, act);
        if (shell_current(ctx) != DOMAIN_SETTINGS) return;
        if (was == V_HOME && g_view == V_ROWS) page_move(settings_dots_tile(cat), 0);
        else if (was == V_ROWS && g_view == V_HOME) page_move(settings_dots_tile(g_cat), 1);
    }
    else if (g_view == V_HOME) home_action(ctx, act);
    else if (g_view == V_ROWS) rows_action(ctx, act);
    else if (settings_list_on_action(ctx, act, g_view == V_CHANGED) == 0) g_view = V_HOME;
}

static void render(app_ctx_t *ctx, SDL_Renderer *r) {
    int top = settings_net_is_open() || settings_usb_is_open() || settings_ssh_pass_is_open() || settings_time_is_open() || settings_ctrl_is_open();
    int over = top || settings_sys_is_open() || settings_choice_is_open();   /* the panel owns focus */
    if (over) kb_focus_suppress(1);
    if (!settings_ctrl_crumb()) {   /* else a panel fills the screen */
        if (g_view == V_CHANGED || g_view == V_FIND) settings_list_render(ctx, r, g_view == V_CHANGED);
        else settings_view_render(ctx, r, g_cat, g_row[g_cat], g_view == V_HOME);
    }
    if (!top && over) kb_focus_suppress(0);   /* a system panel (or the setup wizard) under wi-fi / time keeps no focus */
    settings_sys_render(ctx, r);
    if (top) kb_focus_suppress(0);
    settings_net_render(ctx, r);
    settings_usb_render(ctx, r);
    settings_ssh_pass_render(ctx, r);
    settings_time_render(ctx, r);
    settings_ctrl_render(ctx, r);
    settings_choice_render(ctx, r);
}

/* Only what does something on the focused row. */
static const char *rows_hint(void) {
    static char buf[160];
    setting_item_t *it = focused();
    int live = !set_is_inert(it) && it->kind != KIND_INFO;
    const char *a = !live || it->kind == KIND_LEVEL ? "" : it->kind == KIND_CHOICE ? "[A] Choose  " : it->kind == KIND_TOGGLE ? "[A] Switch  "
                  : it->id == SID_TIME_SYNC ? "[A] Set  " : "[A] Open  ";
    const char *lr = !live || it->kind == KIND_PAGE || it->kind == KIND_TOGGLE ? "" : "[Left/Right] Change  ";
    snprintf(buf, sizeof(buf), "%s%s%s[L1/R1] Category  [B] Back", a, lr, set_can_reset(it) ? "[X] Factory value  " : "");
    return buf;
}

static const char *hint_text(const app_ctx_t *ctx) {
    const char *h = settings_usb_hint();
    if (h || (h = settings_net_hint()) || (h = settings_ssh_pass_hint()) || (h = settings_time_hint()) || (h = settings_ctrl_hint()) ||
        (h = settings_sys_hint()) || (h = settings_choice_hint())) return h;
    if (g_view == V_ROWS) return rows_hint();
    if (g_view != V_HOME) return settings_list_hint(g_view == V_CHANGED);
    return shell_hint_home(ctx, "[A] Open  [X] Find  [Y] What you changed  [B] Back");
}

/* ---- ways in from other places, by row ---- */

void settings_open_wifi(app_ctx_t *ctx) { settings_goto(SID_WIFI); settings_net_open_wifi(ctx); }
void settings_open_bt(app_ctx_t *ctx)   { settings_goto(SID_BT); settings_net_open_bt(ctx); }

/* First-boot prompt: date & time, optionally straight into the date editor. */
void settings_open_datetime(app_ctx_t *ctx, int edit_date) {
    (void)ctx;
    settings_goto(edit_date ? SID_DATE_TIME : SID_TIME_AUTO);
    if (edit_date) settings_time_open(TE_DATE);
}

static const char *breadcrumb(const app_ctx_t *ctx) {
    (void)ctx;
    static char buf[64];
    if (settings_sys_which() == SYS_SETUP) return "Setup";
    if (settings_ctrl_crumb()) snprintf(buf, sizeof(buf), "Settings / %s", settings_ctrl_crumb());
    else if (g_view == V_CHANGED) return "Settings / What you changed";
    else if (g_view == V_FIND) snprintf(buf, sizeof(buf), settings_find_text()[0] ? "Settings / Find: %s" : "Settings / Find", settings_find_text());
    else if (g_view == V_HOME && ui_console()) return "Settings";
    else snprintf(buf, sizeof(buf), "Settings / %s", g_cat_names[g_cat]);
    return buf;
}

/* The tiles and the lists and the wallpapers have their own name in dots; find keeps the band. */
static int bare(const app_ctx_t *ctx) {
    (void)ctx;
    return ui_dots() && g_view != V_FIND;
}

static int modal_open(const app_ctx_t *ctx) {
    (void)ctx;
    return settings_net_is_open() || settings_usb_is_open() || settings_ssh_pass_is_open() || settings_time_is_open() || settings_ctrl_is_open() ||
           settings_sys_is_open() || settings_choice_is_open() || (g_view == V_FIND && settings_find_typing());
}

static int damage(app_ctx_t *ctx, SDL_Rect *out) {
    if (ui_dots() && g_view == V_HOME && !settings_ctrl_is_open()) return modal_open(ctx) ? 0 : settings_dots_damage(g_cat, out);
    return settings_ctrl_damage(ctx, out);
}

static const screen_vtable_t g_vtable = {
    .id = DOMAIN_SETTINGS,
    .name = "Settings",
    .on_enter = on_enter,
    .on_action = on_action,
    .render = render,
    .hint_text = hint_text,
    .breadcrumb = breadcrumb,
    .modal_open = modal_open,
    .damage = damage,
    .bare = bare,
};

/* The shell asks once, at start: the moment to tell search what there is. */
const screen_vtable_t *settings_screen_vtable(void) {
    set_rows_publish();
    return &g_vtable;
}
