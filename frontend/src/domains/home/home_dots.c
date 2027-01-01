/* SPDX-License-Identifier: AGPL-3.0-only */
/* Home in the new look (ui_dots()): flat tiles on black, each as large as what it means, the game left last the
 * largest. This file holds the tiles, where the cursor goes and what the buttons do; home_dots_draw.c draws. */
#include "domains/home/home_dots.h"
#include "core/home_data.h"
#include "core/open_request.h"
#include "core/page_move.h"
#include "domains/media/media_session.h"

#include <stdlib.h>
#include <sys/statvfs.h>

/* On a grid of 64 px, 6 px of air on each side. */
#define U(x, y, w, h) {(x) * 64 + 6, (y) * 64 + 6, (w) * 64 - 12, (h) * 64 - 12}
static const SDL_Rect k_tile[HOME_KEY_COUNT] = {
    [HOME_KEY_RECENTS] = U(0, 0, 10, 8), [HOME_KEY_GAMES] = U(10, 3, 6, 3), [HOME_KEY_MUSIC] = U(10, 6, 6, 2),
    [HOME_KEY_VIDEO] = U(0, 8, 3, 3), [HOME_KEY_PHOTOS] = U(3, 8, 4, 3), [HOME_KEY_READER] = U(7, 8, 3, 3),
    [HOME_KEY_FILES] = U(10, 8, 3, 3), [HOME_KEY_SETTINGS] = U(13, 8, 3, 3),
};
SDL_Rect hd_tile(int key) { return k_tile[key]; }

/* ---- the games played last ---- */

static int g_list[HD_GAMES], g_n, g_at;   /* indexes into recents_list() */
static int g_below = HOME_KEY_VIDEO;      /* the tile under the big one the cursor came from */

int hd_games(void) { return g_n; }
int hd_game_at(void) { return g_at; }

const recent_item_t *hd_game_n(int i) {
    int n = 0;
    const recent_item_t *it = recents_list(&n);
    return i >= 0 && i < g_n && g_list[i] < n ? &it[g_list[i]] : NULL;
}
const recent_item_t *hd_game(void) { return hd_game_n(g_at); }

void home_dots_sync(void) {
    static unsigned rev = ~0u;
    if (rev == recents_rev()) return;
    rev = recents_rev();
    int n = 0;
    const recent_item_t *it = recents_list(&n);
    g_n = 0;
    for (int i = 0; i < n && g_n < HD_GAMES; ++i) if (it[i].cat == REC_GAME && !(home_item_flags(i) & HR_GONE)) g_list[g_n++] = i;
    if (g_at >= g_n) g_at = 0;
}

/* ---- the card ---- */

static long long g_all, g_free;
long long hd_card(long long *left) { *left = g_free; return g_all; }

static void look_at_card(void) {
    const char *root = getenv("POCKET_FILES_ROOT");
    struct statvfs sv;
    g_all = g_free = 0;
    if (statvfs(root && root[0] ? root : "/mnt/SD1", &sv) != 0) return;
    g_all = (long long)sv.f_blocks * (long long)sv.f_frsize;
    g_free = (long long)sv.f_bavail * (long long)sv.f_frsize;
}

void home_dots_enter(void) {
    home_dots_sync();
    g_at = 0;   /* the game left a moment ago is the first */
    look_at_card();
}

/* The first page after a start is not "entered". */
void home_dots_first(void) {
    static int done;
    if (done) return;
    done = 1;
    home_dots_enter();
    if (g_n) g_home_key = HOME_KEY_RECENTS;
}

int hd_song(void) {
    const char *t = media_session_now_title();
    return t && t[0] && (media_session_video_active() || media_session_has_track()) && !media_session_now_stopped();
}

/* ---- buttons ---- */

static int toward(int k, input_action_t act) {
    static const signed char go[HOME_KEY_COUNT][4] = {   /* up, down, left, right; -1 = the edge */
        [HOME_KEY_RECENTS] = {-1, -2, -1, HOME_KEY_GAMES},
        [HOME_KEY_GAMES] = {-1, HOME_KEY_MUSIC, HOME_KEY_RECENTS, -1},
        [HOME_KEY_MUSIC] = {HOME_KEY_GAMES, HOME_KEY_FILES, HOME_KEY_RECENTS, -1},
        [HOME_KEY_VIDEO] = {HOME_KEY_RECENTS, -1, -1, HOME_KEY_PHOTOS},
        [HOME_KEY_PHOTOS] = {HOME_KEY_RECENTS, -1, HOME_KEY_VIDEO, HOME_KEY_READER},
        [HOME_KEY_READER] = {HOME_KEY_RECENTS, -1, HOME_KEY_PHOTOS, HOME_KEY_FILES},
        [HOME_KEY_FILES] = {HOME_KEY_MUSIC, -1, HOME_KEY_READER, HOME_KEY_SETTINGS},
        [HOME_KEY_SETTINGS] = {HOME_KEY_MUSIC, -1, HOME_KEY_FILES, -1},
    };
    int to = go[k][act == ACT_UP ? 0 : act == ACT_DOWN ? 1 : act == ACT_LEFT ? 2 : 3];
    return to == -2 ? g_below : to;
}

int home_dots_action(app_ctx_t *ctx, input_action_t act) {
    home_dots_first();
    home_dots_sync();
    g_home_zone = HOME_ZONE_KEYS;
    switch (act) {
    case ACT_UP: case ACT_DOWN: case ACT_LEFT: case ACT_RIGHT: {
        int to = toward(g_home_key, act);
        if (to < 0) return 1;
        if (to == HOME_KEY_RECENTS && act == ACT_UP) g_below = g_home_key;
        g_home_key = to;
        return 1;
    }
    case ACT_L1: case ACT_R1:
        g_home_key = HOME_KEY_RECENTS;
        if (g_n) g_at = (g_at + (act == ACT_R1 ? 1 : g_n - 1)) % g_n;
        return 1;
    case ACT_CONFIRM:
        if (g_home_key == HOME_KEY_RECENTS) {
            if (g_n) home_open_item(ctx, hd_game());
            else home_activate_key(ctx, HOME_KEY_GAMES);
        } else if (g_home_key == HOME_KEY_MUSIC && hd_song()) home_open_player(ctx);
        else home_activate_key(ctx, g_home_key);
        return 1;
    default: return 0;
    }
}

/* ---- a page out of its tile, and back ---- */

static int g_opened = -1;   /* the page opened from a tile; not one that a button or a game opened */

void home_dots_opened(app_ctx_t *ctx, int key) {
    g_opened = key != HOME_KEY_RECENTS && shell_current(ctx) != DOMAIN_HOME ? (int)shell_current(ctx) : -1;
    if (g_opened >= 0) page_move(k_tile[key], 0);
}

void home_dots_back(domain_id_t from) {
    if (g_opened == (int)from && g_home_key != HOME_KEY_RECENTS) page_move(k_tile[g_home_key], 1);
    g_opened = -1;
}

const char *home_dots_hint(void) {
    if (g_home_key == HOME_KEY_RECENTS && g_n > 1) return "[A] Continue  [L1/R1] Other games  [X] Search  [Y] History  [MENU] Control Center";
    if (g_home_key == HOME_KEY_RECENTS && g_n) return "[A] Continue  [X] Search  [Y] History  [MENU] Control Center";
    if (g_home_key == HOME_KEY_RECENTS) return "[A] Open Games  [X] Search  [Y] History  [MENU] Control Center";
    return "[A] Open  [X] Search  [Y] History  [MENU] Control Center";
}
