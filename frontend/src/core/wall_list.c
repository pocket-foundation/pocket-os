/* SPDX-License-Identifier: AGPL-3.0-only */
/* The list of wallpapers: names, collections, the last ones used, the random
 * pick and the daily change (docs/ux/lock-wallpaper.md; core/wallpaper.h).
 * Files and pixels are in core/wallpaper.c.
 *
 * Numbers are saved in settings.conf, so a picture never changes its own:
 * append new ones at the end of NAMES and put them in a collection. A tab's place
 * is saved too (wall_daily): new collections go last. */
#include "core/wallpaper.h"
#include "core/clock.h"
#include "core/prefs.h"
#include "core/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *const NAMES[WALL_ID_MAX] = {
    "hills", "keycaps", "waves", "rings", "stripes", "dots",                                         /* 1..6 */
    "fjord", "pines", "dunes", "reef", "birch", "jungle", "mesa", "koi", "tulips", "river",          /* 7..16 */
    "clouds", "crescent", "aurora", "sunset", "saturn", "balloons", "comet", "eclipse", "storm", "rainbow",   /* 17..26 */
    "facets", "arches", "quarters", "drift", "bloom", "balance", "ribbon", "overlap", "cubes", "bends",       /* 27..36 */
    "scales", "hive", "plaid", "meander", "knit", "contours", "terrazzo", "quilt", "weave", "reeds",          /* 37..46 */
    "catnap", "lamp", "teacup", "paperboat", "cassette", "umbrella", "socks", "bicycle", "fishbowl", "books", /* 47..56 */
    "gamepad", "arcade", "handheld", "cartridges", "joystick", "lives", "platforms", "racer", "starship",     /* 57..65 */
    "bricks", "dungeon", "dice",                                                                     /* 66..68 */
    /* For Console UI, drawn in dots (2027-01-01). 100 and 101 are WALL_CUSTOM and WALL_PLAIN: no names there. */
    "tuner", "gauge", "dimmer", "bezel", "level", "mercury", "metronome", "hourglass", "cradle", "punchtape",
    "moon", "orbits", "atlas", "galaxy", "satellite", "starwhale", "phases", "startrails", "corona", "gravity",
    "swell", "spectrum", "ripple", "sonar", "tremor", "vinyl", "faders", "meters", "tincan", "scope",
    "peaks",
    NULL, NULL,
    "skyline", "lighthouse", "nightdrive", "bridge", "firstsnow", "volcano", "turbines", "fireflies", "tide", "wire",
    "sheep", "cactus", "octopus", "dandelion", "ants", "dominoes", "ladybird", "peas", "cobweb",
};

static const char *const TABS[WALL_TAB_N] = {"Yours", "Nature", "Sky", "Shapes", "Patterns", "Little things", "Games",
                                               "Dials", "Space", "Signals", "Places", "Dot life"};
/* The order on screen; 0 ends a row. */
static const unsigned char SETS[WALL_TAB_N][WALL_SET_MAX] = {
    {0},
    {1, 3, 7, 8, 14, 9, 15, 10, 11, 12, 16, 13},
    {19, 22, 17, 23, 18, 24, 26, 21, 25, 20},
    {4, 28, 32, 36, 31, 35, 30, 27, 34, 29, 33},
    {6, 5, 42, 38, 41, 40, 39, 44, 46, 37, 43, 45},
    {2, 54, 56, 51, 47, 55, 48, 50, 53, 49, 52},
    {57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68},
    {69, 70, 71, 72, 73, 74, 75, 76, 77, 78},
    {79, 80, 81, 82, 83, 84, 85, 86, 87, 88},
    {89, 90, 91, 92, 93, 94, 95, 96, 97, 98},
    {99, 102, 103, 104, 105, 106, 107, 108, 109, 110},
    {111, 112, 113, 114, 115, 116, 117, 118, 119, 120},
};

/* Console UI shows its own collections first, Classic UI last: places on screen, never saved. */
#define OWN_TABS 5
int wall_tab_at(int pos) {
    if (pos <= 0 || pos >= WALL_TAB_N || !ui_dots()) return pos;
    return pos <= OWN_TABS ? WALL_TAB_N - OWN_TABS - 1 + pos : pos - OWN_TABS;
}
int wall_tab_pos(int tab) {
    for (int i = 0; i < WALL_TAB_N; ++i) if (wall_tab_at(i) == tab) return i;
    return 0;
}

int wall_is_stock(int id) { return id >= 1 && id <= WALL_ID_MAX && NAMES[id - 1]; }
static int valid(int id)  { return wall_is_stock(id) || id == WALL_CUSTOM || id == WALL_PLAIN; }

const char *wall_file(int id) { return NAMES[wall_is_stock(id) ? id - 1 : 0]; }

const char *wall_name(int id) {
    static const char *const two[][2] = {{"punchtape", "Punch tape"}, {"starwhale", "Star whale"}, {"startrails", "Star trails"}, {"tincan", "Tin can"}, {"nightdrive", "Night drive"}, {"firstsnow", "First snow"}};
    static char shown[24];   /* the file's name, written as a title */
    for (size_t i = 0; wall_is_stock(id) && i < sizeof(two) / sizeof(two[0]); ++i) if (!strcmp(NAMES[id - 1], two[i][0])) return two[i][1];
    if (wall_is_stock(id)) { snprintf(shown, sizeof(shown), "%s", NAMES[id - 1]); shown[0] = (char)(shown[0] - 'a' + 'A'); }
    return wall_is_stock(id) ? shown : id == WALL_CUSTOM ? "My photo" : id == WALL_PLAIN ? "Plain" : "";
}

const char *wall_tab_name(int tab) { return tab >= 0 && tab < WALL_TAB_N ? TABS[tab] : ""; }

int wall_set_of(int id) {
    for (int t = 1; t < WALL_TAB_N; ++t)
        for (int i = 0; i < WALL_SET_MAX && SETS[t][i]; ++i)
            if (SETS[t][i] == id) return t;
    return WALL_TAB_YOURS;
}

/* ---- the choice ---- */

int wall_chosen(void) {
    int id = prefs_get()->lock_wall;
    return valid(id) ? id : WALL_NONE;
}

int wall_current(void) {
    int id = wall_chosen();
    if (id != WALL_NONE && wall_readable(id)) return id;
    return wall_readable(1) ? 1 : WALL_PLAIN;
}

int wall_daily(void) { return prefs_get()->wall_daily; }

const char *wall_label(void) { return wall_daily() ? "New every day" : wall_name(wall_current()); }

static int today(void) {   /* 20261224; 0 while the clock is not set */
    struct tm t;
    if (!clock_valid()) return 0;
    clock_local(&t);
    return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}

/* Saves p; on a write error the old settings stay in force. */
static int commit(sys_prefs_t *p) {
    sys_prefs_t old = *prefs_get();
    if (sys_hw_prefs_save(p) == 0) { wall_changed(); return 0; }
    sys_hw_prefs_save(&old);
    return -1;
}

/* The picture in use stays reachable in "yours": it moves behind the new one. */
static void remember(sys_prefs_t *p, int id) {
    int was = wall_current(), out[WALL_RECENT_N], n = 0;
    int in[2 + WALL_RECENT_N] = {id, was};
    for (int i = 0; i < WALL_RECENT_N; ++i) in[2 + i] = p->wall_recent[i];
    for (int i = 0; i < 2 + WALL_RECENT_N && n < WALL_RECENT_N; ++i) {
        int dup = !wall_is_stock(in[i]);
        for (int k = 0; k < n; ++k) dup |= out[k] == in[i];
        if (!dup) out[n++] = in[i];
    }
    for (int i = 0; i < WALL_RECENT_N; ++i) p->wall_recent[i] = i < n ? out[i] : 0;
}

static int set_wall(int id, int keep_daily) {
    sys_prefs_t p = *prefs_get();
    if (valid(id)) remember(&p, id);
    p.lock_wall = valid(id) ? id : WALL_NONE;
    if (!keep_daily) p.wall_daily = 0;
    else if (p.wall_daily) p.wall_day = today();
    return commit(&p);
}

int wall_first_look(int dots) {
    sys_prefs_t p = *prefs_get();
    p.ui_look = dots;
    if (p.lock_wall == WALL_NONE || p.lock_wall == WALL_CONSOLE) p.lock_wall = dots ? WALL_CONSOLE : WALL_NONE;
    return commit(&p);
}

int wall_use(int id)       { return set_wall(id, 0); }
int wall_use_today(int id) { return set_wall(id, 1); }

int wall_daily_set(int mode) {
    sys_prefs_t p = *prefs_get();
    p.wall_daily = mode >= 0 && mode <= WALL_TAB_N ? mode : 0;
    p.wall_day = today();   /* today's picture stays; the next one comes tomorrow */
    return commit(&p);
}

const char *wall_daily_name(int mode, char *buf, size_t cap) {
    if (mode <= 0) return "Off";
    if (mode == WALL_DAILY_ALL) return "From all";
    snprintf(buf, cap, "From %s", wall_tab_name(mode - 1));
    if (cap > 5) buf[5] = (char)(buf[5] | 32);   /* "From nature" */
    return buf;
}

/* ---- lists and picks ---- */

int wall_tab_items(int tab, int *ids) {
    int n = 0;
    if (tab > 0 && tab < WALL_TAB_N) {
        while (n < WALL_SET_MAX && SETS[tab][n]) { ids[n] = SETS[tab][n]; ++n; }
        return n;
    }
    int cur = wall_current();
    const sys_prefs_t *p = prefs_get();
    if (wall_is_stock(cur)) ids[n++] = cur;   /* the one in use first, also before anything was chosen */
    for (int i = 0; i < WALL_RECENT_N && n < WALL_RECENT_N; ++i)
        if (wall_is_stock(p->wall_recent[i]) && p->wall_recent[i] != cur) ids[n++] = p->wall_recent[i];
    if (wall_custom_exists()) ids[n++] = WALL_CUSTOM;
    ids[n++] = WALL_PLAIN;
    return n;
}

int wall_can_remove(int id) {
    if (id == WALL_CUSTOM) return wall_custom_exists();
    if (id == wall_current()) return 0;   /* the one in use is always listed */
    for (int i = 0; i < WALL_RECENT_N; ++i) if (wall_is_stock(id) && prefs_get()->wall_recent[i] == id) return 1;
    return 0;
}

int wall_remove(int id) {
    sys_prefs_t p = *prefs_get();
    int n = 0;
    if (!wall_can_remove(id)) return -1;
    if (id != WALL_CUSTOM) {
        for (int i = 0; i < WALL_RECENT_N; ++i) if (p.wall_recent[i] != id) p.wall_recent[n++] = p.wall_recent[i];
        while (n < WALL_RECENT_N) p.wall_recent[n++] = 0;
        return commit(&p);
    }
    if (p.lock_wall == WALL_CUSTOM) {   /* the setting first: it never points at a file that is gone */
        p.lock_wall = WALL_NONE;
        if (commit(&p) != 0) return -1;
    }
    return wall_delete_custom();
}

static int recent(int id) {
    const sys_prefs_t *p = prefs_get();
    if (id == wall_current()) return 1;
    for (int i = 0; i < WALL_RECENT_N; ++i) if (p->wall_recent[i] == id) return 1;
    return 0;
}

int wall_surprise(int not_id) {
    static int seeded;
    int pick[WALL_ID_MAX], n = 0;
    if (!seeded) { srand((unsigned)time(NULL) ^ SDL_GetTicks()); seeded = 1; }
    for (int id = 1; id <= WALL_ID_MAX; ++id)
        if (id != not_id && !recent(id) && wall_readable(id)) pick[n++] = id;
    return n ? pick[rand() % n] : wall_current();
}

/* The daily picture walks its set, so each one comes once before any repeats;
 * "from all" walks in steps of 19 (no common factor with the 118 pictures), which jumps between the collections. */
static int next_daily(int mode) {
    int ids[WALL_ID_MAX], n = 0, at = -1, step = 1, cur = wall_current();
    if (mode == WALL_DAILY_ALL) { step = 19; for (int id = 1; id <= WALL_ID_MAX; ++id) if (wall_is_stock(id)) ids[n++] = id; }
    else n = wall_tab_items(mode - 1, ids);
    for (int i = 0; i < n; ++i) if (ids[i] == cur) at = i;
    for (int i = 1; i <= n; ++i) {
        int k = at < 0 ? i - 1 : (at + i * step) % n;
        if (wall_readable(ids[k])) return ids[k];
    }
    return WALL_NONE;
}

int wall_day_check(void) {
    const sys_prefs_t *p = prefs_get();
    if (p->wall_daily <= 0) return 0;
    int d = today();
    if (!d || d == p->wall_day) return 0;
    int id = next_daily(p->wall_daily);
    return id != WALL_NONE && wall_use_today(id) == 0;
}
