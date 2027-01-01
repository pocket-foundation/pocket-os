/* SPDX-License-Identifier: AGPL-3.0-only */
/* Home: state and input for the main layout (home_main.c draws it) and the
 * entry to recent activity (home_recent*.c). */
#include "domains/home/home_screen.h"
#include "domains/home/home_recent.h"
#include "domains/home/home_dots.h"
#include "domains/media/media_session.h"
#include "core/open_request.h"
#include "core/ui.h"
#include "core/wallpaper.h"

#include <stddef.h>

int g_home_zone = HOME_ZONE_KEYS;
int g_home_key = HOME_KEY_GAMES;

static void on_enter(app_ctx_t *ctx, domain_id_t from) {
    (void)ctx;
    if (ui_dots()) home_dots_back(from);
    wall_day_check();        /* a new day: the next wallpaper, when that is on */
    home_recent_refresh();   /* resume points / missing files may have changed while away */
    if (ui_dots()) home_dots_enter();
    home_console_enter();    /* greeting: read the hour once per visit */
}

void home_open_player(app_ctx_t *ctx) {
    if (media_session_video_active()) media_session_set_tab(MEDIA_TAB_VIDEO);
    else if (media_session_status()->title[0]) media_session_set_tab(MEDIA_TAB_MUSIC);
    media_session_set_from_browse(0);
    media_session_set_browse(0);
    shell_push(ctx, DOMAIN_MEDIA);
}

void home_activate_key(app_ctx_t *ctx, int k) {
    switch (k) {
    case HOME_KEY_RECENTS: open_request_set(DOMAIN_GAMES, OPEN_GAMES_RECENTS, NULL); shell_goto(ctx, DOMAIN_GAMES); break;
    case HOME_KEY_GAMES:  shell_goto(ctx, DOMAIN_GAMES); break;
    case HOME_KEY_MUSIC:  media_session_set_tab(MEDIA_TAB_MUSIC); media_session_set_browse(1); shell_goto(ctx, DOMAIN_MEDIA); break;
    case HOME_KEY_VIDEO:  media_session_set_tab(MEDIA_TAB_VIDEO); media_session_set_browse(1); shell_goto(ctx, DOMAIN_MEDIA); break;
    case HOME_KEY_PHOTOS: shell_goto(ctx, DOMAIN_PHOTOS); break;
    case HOME_KEY_READER: shell_goto(ctx, DOMAIN_EBOOK); break;
    case HOME_KEY_FILES:  shell_goto(ctx, DOMAIN_FILES); break;
    default: shell_push(ctx, DOMAIN_SETTINGS); break;
    }
}

/* Modern keypad: recents games music / video photos reader / files settings
 * (two wide). Up/Down wrap and keep the column; Left/Right walk the order and
 * wrap. Left from video or files leaves the keypad for the display window /
 * continue row beside it. */
static int g_home_col;   /* column to come back to from the wide settings key */
static void keypad_move(input_action_t act, int has_cont) {
    int k = g_home_key, row = k / 3, col = k == HOME_KEY_SETTINGS ? g_home_col : k % 3;
    if (act == ACT_UP || act == ACT_DOWN) {
        row = (row + (act == ACT_UP ? 2 : 1)) % 3;
        g_home_key = row == 2 && col > 0 ? HOME_KEY_SETTINGS : row * 3 + col;
        g_home_col = col;
        return;
    }
    if (act != ACT_LEFT && act != ACT_RIGHT) return;
    if (act == ACT_LEFT && (k == HOME_KEY_VIDEO || k == HOME_KEY_FILES)) {
        g_home_zone = (k == HOME_KEY_VIDEO || !has_cont) ? HOME_ZONE_DISPLAY : HOME_ZONE_CONTINUE;
        return;
    }
    g_home_key = (k + (act == ACT_RIGHT ? 1 : HOME_KEY_COUNT - 1)) % HOME_KEY_COUNT;
    g_home_col = g_home_key == HOME_KEY_SETTINGS ? 1 : g_home_key % 3;
}

static void on_return(app_ctx_t *ctx, domain_id_t from) { (void)ctx; if (ui_dots()) home_dots_back(from); }

static void on_action(app_ctx_t *ctx, input_action_t act) {
    if (hr_active) {
        home_recent_on_action(ctx, act);
        return;
    }
    if (act == ACT_SEC) { home_recent_open(); return; }
    if (act == ACT_CTX) { shell_push(ctx, DOMAIN_SEARCH); return; }
    if (ui_dots()) {
        int key = g_home_key;
        home_dots_action(ctx, act);
        if (act == ACT_CONFIRM) home_dots_opened(ctx, key);
        return;
    }
    if (ui_console()) { home_console_action(ctx, act); return; }
    int has_cont = home_continue_item(NULL) != NULL;
    if (g_home_zone == HOME_ZONE_CONTINUE && !has_cont) g_home_zone = HOME_ZONE_DISPLAY;

    if (g_home_zone == HOME_ZONE_KEYS) {
        if (act == ACT_CONFIRM) home_activate_key(ctx, g_home_key);
        else keypad_move(act, has_cont);
        return;
    }
    if (act == ACT_RIGHT || act == ACT_BACK) {
        if (act == ACT_RIGHT && g_home_zone == HOME_ZONE_CONTINUE) g_home_key = HOME_KEY_FILES;
        else if (act == ACT_RIGHT) g_home_key = HOME_KEY_GAMES;
        g_home_zone = HOME_ZONE_KEYS;
    } else if (act == ACT_UP || act == ACT_DOWN) {
        if (has_cont) g_home_zone = (g_home_zone == HOME_ZONE_DISPLAY) ? HOME_ZONE_CONTINUE : HOME_ZONE_DISPLAY;
    } else if (act == ACT_CONFIRM) {
        if (g_home_zone == HOME_ZONE_DISPLAY) home_open_player(ctx);
        else home_open_item(ctx, home_continue_item(NULL));
    }
}

void home_draw_art(SDL_Renderer *r, SDL_Texture *art, int x, int y, int sz) {
    int tw = 1, th = 1;
    SDL_QueryTexture(art, NULL, NULL, &tw, &th);
    int w = sz, h = sz * th / tw;
    if (h > sz) { h = sz; w = sz * tw / th; }
    SDL_Rect d = {x + (sz - w) / 2, y + (sz - h) / 2, w, h};
    SDL_RenderCopy(r, art, NULL, &d);
}

static void render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!ui_console() || hr_active) home_console_forget();
    if (hr_active) home_recent_render(ctx, r);
    else if (ui_dots()) home_dots_render(ctx, r);
    else if (ui_console()) home_render_console(ctx, r);
    else home_render_main(ctx, r);
}

static int damage(app_ctx_t *ctx, SDL_Rect *out) {
    if (hr_active || !ui_console()) return 0;
    return ui_dots() ? home_dots_damage(out) : home_console_damage(ctx, out);
}

static const char *hint_text(const app_ctx_t *ctx) {
    (void)ctx;
    if (hr_active) return ui_dots() ? hr_dots_hint(home_recent_hint()) : home_recent_hint();
    if (ui_dots()) return home_dots_hint();
    return "[A] Open  [Y] Recent  [X] Search  [MENU] Control Center";
}

static int bare(const app_ctx_t *ctx) { (void)ctx; return ui_dots(); }
static const char *hint_meta(const app_ctx_t *ctx) { (void)ctx; return ui_dots() && hr_active ? hr_dots_meta() : NULL; }

static const char *breadcrumb(const app_ctx_t *ctx) {
    (void)ctx;
    return hr_active ? "Recent Activity" : NULL;
}

static int modal_open(const app_ctx_t *ctx) {
    (void)ctx;
    return hr_active && (hr_sheet || hr_confirm);
}

static const screen_vtable_t g_vtable = {
    .id = DOMAIN_HOME,
    .name = "Home",
    .on_enter = on_enter,
    .on_return = on_return,
    .on_action = on_action,
    .render = render,
    .hint_text = hint_text,
    .breadcrumb = breadcrumb,
    .modal_open = modal_open,
    .damage = damage,
    .bare = bare,
    .hint_meta = hint_meta,
};

const screen_vtable_t *home_screen_vtable(void) { return &g_vtable; }
