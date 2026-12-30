/* SPDX-License-Identifier: AGPL-3.0-only */
/* Covers or list, per system (games_view.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_view.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "core/prefs.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_fav.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_wall.h"

#include <stdio.h>
#include <string.h>

#define SLOT_FAV GAMES_CON_COUNT
static signed char g_pick[GAMES_CON_COUNT + 1];   /* 0 auto, else 1 + GV_COVERS / GV_LIST */
static signed char g_pics[GAMES_CON_COUNT];       /* 0 not looked yet, 1 none, 2 some */
static int         g_loaded;

static const char *slot_name(int s) { return s == SLOT_FAV ? "favorites" : games_lib_console(s)->folder; }

static void file_path(char *out, size_t cap) {
    char d[480];
    prefs_dir(d, sizeof(d));
    snprintf(out, cap, "%s/game-view.tsv", d[0] ? d : "/tmp");
}

static void load(void) {
    char p[512], line[96];
    g_loaded = 1;
    file_path(p, sizeof(p));
    FILE *f = fopen(p, "r");
    while (f && fgets(line, sizeof(line), f)) {
        char *t = strchr(line, '\t');
        if (!t) continue;
        *t = '\0';
        for (int s = 0; s <= SLOT_FAV; ++s)
            if (!strcmp(slot_name(s), line)) g_pick[s] = (signed char)(1 + (strncmp(t + 1, "list", 4) ? GV_COVERS : GV_LIST));
    }
    if (f) fclose(f);
}

static void save(void) {
    if (dev_snapshot_active()) return;
    char p[512];
    file_path(p, sizeof(p));
    fsx_out_t o;
    FILE *f = fsx_begin(&o, p);
    if (!f) return;
    for (int s = 0; s <= SLOT_FAV; ++s)
        if (g_pick[s]) fprintf(f, "%s\t%s\n", slot_name(s), g_pick[s] == 1 + GV_LIST ? "list" : "covers");
    fsx_commit(&o, 0);
}

static int has_pics(int con) {
    if (con == games_ports_con()) return 1;   /* a port keeps its picture in its own folder (games_cover_port.c) */
    if (!g_pics[con]) g_pics[con] = games_cover_any(con) ? 2 : 1;
    return g_pics[con] == 2;
}

games_view_t games_view_of(int con) {
    if (con == WALL_TAB_REC) return GV_RECENTS;
    if (con >= 0 && con == games_ports_con()) return GV_PORTS;
    int s = con == WALL_TAB_FAV ? SLOT_FAV : con;
    if (s < 0 || s > SLOT_FAV) return GV_COVERS;
    if (!g_loaded) load();
    if (g_pick[s]) return (games_view_t)(g_pick[s] - 1);
    if (s != SLOT_FAV) return has_pics(con) ? GV_COVERS : GV_LIST;
    wall_ref_t one;
    games_fav_collect(&one, 1);   /* makes the list if it was dropped */
    for (int c = 0; c < GAMES_CON_COUNT; ++c)   /* favorites: covers once a system with one has pictures */
        if (games_fav_lists(c) && has_pics(c)) return GV_COVERS;
    return GV_LIST;
}

void games_view_flip(int con) {
    int s = con == WALL_TAB_FAV ? SLOT_FAV : con;
    if (s < 0 || s > SLOT_FAV) return;
    g_pick[s] = (signed char)(1 + (games_view_of(con) == GV_LIST ? GV_COVERS : GV_LIST));
    save();
}

void games_view_invalidate(void) { memset(g_pics, 0, sizeof(g_pics)); }
