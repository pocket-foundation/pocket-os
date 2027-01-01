/* SPDX-License-Identifier: AGPL-3.0-only */
/* What Home's tiles say about the apps: counts kept from the last look, and who draws a game (core/home_data.h). */
#include "core/home_data.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "core/prefs.h"

#include <stdio.h>
#include <string.h>

static int          g_n[HOME_FACTS];
static int          g_loaded;
static home_game_fn g_game;

static void path_of(char *out, size_t cap) {
    char dir[512];
    prefs_dir(dir, sizeof(dir));
    snprintf(out, cap, "%.500s/home-counts", dir);
}

static void load(void) {
    if (g_loaded) return;
    g_loaded = 1;
    for (int i = 0; i < HOME_FACTS; ++i) g_n[i] = -1;
    if (dev_snapshot_active()) return;
    char p[520];
    path_of(p, sizeof(p));
    FILE *f = fopen(p, "r");
    if (!f) return;
    for (int i = 0; i < HOME_SAVED; ++i) if (fscanf(f, "%d", &g_n[i]) != 1 || g_n[i] < -1) { g_n[i] = -1; break; }
    fclose(f);
}

void home_fact_set(int what, int n) {
    load();
    if (what < 0 || what >= HOME_FACTS || g_n[what] == n) return;
    g_n[what] = n;
    if (what >= HOME_SAVED || dev_snapshot_active()) return;
    char p[520];
    path_of(p, sizeof(p));
    fsx_out_t o;
    FILE *f = fsx_begin(&o, p);
    if (!f) return;
    for (int i = 0; i < HOME_SAVED; ++i) fprintf(f, "%d\n", g_n[i]);
    fsx_commit(&o, 0);
}

int home_fact(int what) { load(); return what >= 0 && what < HOME_FACTS ? g_n[what] : -1; }

void home_game_register(home_game_fn fn) { g_game = fn; }
void home_game(struct SDL_Renderer *r, const recent_item_t *it, int w, int h, home_game_t *out) {
    memset(out, 0, sizeof(*out));
    if (g_game && it && it->cat == REC_GAME) g_game(r, it, w, h, out);
}
