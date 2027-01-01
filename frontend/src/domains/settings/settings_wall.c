/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> look -> wallpaper: the picker's buttons (docs/ux/lock-wallpaper.md).
 * Twelve tabs (yours and eleven collections); in each, one row of small pictures and
 * the focused one large with the clock on it. A looks at it full size (the
 * shell's lock_wall.c, where A uses it), X jumps to a random one, Y opens the
 * options: a new one every day, a photo, plain, and in yours remove. Drawing: settings_wall_draw.c. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_wall.h"
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/settings_screen.h"
#include "core/kb.h"
#include "core/open_request.h"

#include <stdio.h>
#include <string.h>

wallp_t wp;
static int g_shown;

static void load_tab(void) {
    wp.n = wall_tab_items(wp.tab, wp.ids);
    if (wp.tab == WALL_TAB_YOURS) wp.ids[wp.n++] = WP_ADD;
    if (wp.sel[wp.tab] >= wp.n) wp.sel[wp.tab] = wp.n - 1;
    wp.gen = wall_gen();
}

static void go_tab(int tab) {
    if (tab < 0 || tab >= WALL_TAB_N) return;   /* stops at the ends, like the row */
    wp.tab = tab;
    wp.moved = SDL_GetTicks();
    load_tab();
}

static void step_tab(int d) {
    int pos = wall_tab_pos(wp.tab) + d;
    if (pos >= 0 && pos < WALL_TAB_N) go_tab(wall_tab_at(pos));
}

/* Puts the focus on a picture: in the tab on screen when it is there, else in its own. */
static void show(int id) {
    load_tab();
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < wp.n; ++i) if (wp.ids[i] == id) { wp.sel[wp.tab] = i; wp.moved = SDL_GetTicks(); return; }
        go_tab(wall_set_of(id));
    }
}

int wallp_focus(void) { return wp.ids[wp.sel[wp.tab]]; }

void wallp_open(void) {
    wallp_draw_reset();
    memset(&wp, 0, sizeof(wp));
    g_shown = 1;
    wall_look_take();
    wp.tab = wall_set_of(wall_current());
    show(wall_current());
    wp.moved = 0;   /* nothing to wait for */
}

void settings_open_wallpaper(void) { settings_ctrl_open(CTRL_WALL); }
int  settings_wallpaper_open(void) { return g_shown; }

/* A photo or a picture came back from the full-size view. */
static void sync(void) {
    int id = wall_look_take();
    if (id != WALL_NONE) show(id);
    else if (wp.gen != wall_gen()) show(wall_current());
}

static void choose_photo(app_ctx_t *ctx) {
    wp.sheet = 0;
    open_request_set(DOMAIN_PHOTOS, NULL, "wallpaper");   /* Photos opens as a picker; the editor brings us back */
    shell_push(ctx, DOMAIN_PHOTOS);
}

/* ---- options ---- */

/* off, from all, from this collection; one set elsewhere stays in the list. */
static int daily_modes(int *m) {
    int n = 0, cur = wall_daily();
    m[n++] = 0;
    m[n++] = WALL_DAILY_ALL;
    if (wp.tab != WALL_TAB_YOURS) m[n++] = 1 + wp.tab;
    for (int i = 0; i < n; ++i) if (m[i] == cur) return n;
    m[n++] = cur;
    return n;
}

static void step_daily(app_ctx_t *ctx, int dir, int wrap) {
    int m[4], n = daily_modes(m), at = 0;
    for (int i = 0; i < n; ++i) if (m[i] == wall_daily()) at = i;
    int to = wrap ? (at + dir + n) % n : at + dir;
    if (to < 0 || to >= n) return;
    if (wall_daily_set(m[to]) != 0) shell_toast(ctx, "Could not save the setting", 1);
    wp.gen = wall_gen();
}

int wallp_rows(void) { return wp.tab == WALL_TAB_YOURS && wall_can_remove(wallp_focus()) ? WPR_N : WPR_REMOVE; }

/* My photo asks once more: its cropped copy is deleted. A stock picture only leaves the list. */
static void remove_it(app_ctx_t *ctx) {
    int id = wallp_focus();
    if (id == WALL_CUSTOM && !wp.armed) { wp.armed = 1; return; }
    wp.sheet = wp.armed = 0;
    int rc = wall_remove(id);
    load_tab();
    wp.moved = SDL_GetTicks();
    shell_toast(ctx, rc != 0 ? "Couldn't remove that" : id == WALL_CUSTOM ? "Photo removed from your wallpapers" : "Removed from Yours", rc != 0);
}

static void sheet_action(app_ctx_t *ctx, input_action_t act) {
    if (wp.row == WPR_REMOVE && act == ACT_CONFIRM) { remove_it(ctx); return; }
    if (wp.armed) { wp.armed = 0; return; }   /* another key only takes the question back */
    if (act == ACT_BACK || act == ACT_SEC) wp.sheet = 0;
    else if (act == ACT_UP && wp.row > 0) --wp.row;
    else if (act == ACT_DOWN && wp.row < wallp_rows() - 1) ++wp.row;
    else if (wp.row == WPR_DAILY && (act == ACT_LEFT || act == ACT_RIGHT)) step_daily(ctx, act == ACT_RIGHT ? 1 : -1, 0);
    else if (act != ACT_CONFIRM) return;
    else if (wp.row == WPR_DAILY) step_daily(ctx, 1, 1);
    else if (wp.row == WPR_PHOTO) choose_photo(ctx);
    else if (wall_use(WALL_PLAIN) != 0) shell_toast(ctx, "Could not save the wallpaper", 1);
    else {
        wp.sheet = 0;
        go_tab(WALL_TAB_YOURS);
        show(WALL_PLAIN);
        shell_toast(ctx, "Wallpaper set", 0);
    }
}

/* ---- buttons ---- */

int wallp_on_action(app_ctx_t *ctx, input_action_t act) {
    sync();
    if (wp.sheet) { sheet_action(ctx, act); return 1; }
    int *sel = &wp.sel[wp.tab], id = wallp_focus();
    if (act == ACT_BACK || act == ACT_QUICK) { wallp_draw_reset(); g_shown = 0; return 0; }
    if ((act == ACT_LEFT && *sel > 0) || (act == ACT_RIGHT && *sel < wp.n - 1)) {
        *sel += act == ACT_RIGHT ? 1 : -1;
        wp.moved = SDL_GetTicks();
    } else if (act == ACT_L1 || act == ACT_UP) step_tab(-1);
    else if (act == ACT_R1 || act == ACT_DOWN) step_tab(+1);
    else if (act == ACT_SEC) { wp.sheet = 1; wp.row = wp.armed = 0; }
    else if (act == ACT_CTX) {
        int any = wall_surprise(id);
        wall_edit_request(any, NULL, wall_set_of(any));
    } else if (act == ACT_CONFIRM && id == WP_ADD) choose_photo(ctx);
    else if (act == ACT_CONFIRM && !wall_readable(id)) shell_toast(ctx, "This wallpaper is missing", 1);
    else if (act == ACT_CONFIRM) wall_edit_request(id, NULL, wp.tab);
    return 1;
}

void wallp_render(app_ctx_t *ctx, SDL_Renderer *r) {
    sync();
    if (wp.sheet) kb_focus_suppress(1);
    wallp_page_render(ctx, r);
    if (wp.sheet) { kb_focus_suppress(0); wallp_sheet_render(ctx, r); }
}

const char *wallp_hint(void) {
    if (wp.sheet && wp.armed) return "[A] Remove  [B] Keep it";
    if (wp.sheet) return wp.row == WPR_DAILY ? "[Up/Down] Choose  [Left/Right] Change  [B] Back" : "[Up/Down] Choose  [A] Select  [B] Back";
    return wallp_focus() == WP_ADD ? "[A] Add  [X] Surprise me  [Y] Options  [L1/R1] Collection  [B] Back"
                                   : "[A] Look  [X] Surprise me  [Y] Options  [L1/R1] Collection  [B] Back";
}
