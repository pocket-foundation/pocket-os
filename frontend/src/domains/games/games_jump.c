/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_jump.h"
#include "core/recents.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_saves.h"

#include <stdio.h>
#include <string.h>

static games_jump_t g_jump;
static unsigned     g_rev = ~0u, g_sgen;
static int          g_valid;

static wall_ref_t   g_rec[RECENTS_MAX];   /* the recents tab, newest first */
static int          g_rec_n, g_rec_valid;
static unsigned     g_rec_rev;

void games_jump_invalidate(void) { g_valid = g_rec_valid = 0; }

void games_ago(time_t when, char *out, size_t cap) {
    time_t now = time(NULL);
    out[0] = '\0';
    if (when < 1577836800 || now < 1577836800) return;   /* before 2020: the clock was not set */
    long d = (long)(now - when);
    if (d < 0) d = 0;
    if (d < 90) snprintf(out, cap, "just now");
    else if (d < 3600) snprintf(out, cap, "%ld min ago", (d + 30) / 60);
    else if (d < 86400) snprintf(out, cap, "%ld h ago", (d + 1800) / 3600);
    else snprintf(out, cap, "%ld d ago", (d + 43200) / 86400);
}

/* Library position of `path`; 1 when found. */
static int find_rom(const char *path, int *con, int *idx) {
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        int n = 0;
        const game_rom_t *roms = games_lib_roms(c, &n);
        for (int i = 0; i < n; ++i)
            if (strcmp(roms[i].path, path) == 0) { *con = c; *idx = i; return 1; }
    }
    return 0;
}

/* Found once per history / library change: the wall header asks every frame. */
int games_jump_recent(wall_ref_t *out, int cap) {
    if (!g_rec_valid || g_rec_rev != recents_rev()) {
        int n = 0, con, idx;
        const recent_item_t *it = recents_list(&n);
        g_rec_valid = 1; g_rec_rev = recents_rev(); g_rec_n = 0;
        for (int i = 0; i < n && g_rec_n < RECENTS_MAX; ++i) {
            if (it[i].cat != REC_GAME || games_is_portmaster(it[i].path) || !find_rom(it[i].path, &con, &idx)) continue;
            g_rec[g_rec_n].con = (short)con; g_rec[g_rec_n++].idx = (short)idx;
        }
    }
    int k = g_rec_n < cap ? g_rec_n : cap;
    if (out) memcpy(out, g_rec, (size_t)k * sizeof(*out));
    return k;
}

static unsigned g_mrev;
const games_jump_t *games_jump_get(void) {
    if (g_valid && g_rev == recents_rev() && g_sgen == games_saves_gen() && g_mrev == games_marks_rev()) return &g_jump;
    g_valid = 1; g_rev = recents_rev(); g_sgen = games_saves_gen(); g_mrev = games_marks_rev();
    memset(&g_jump, 0, sizeof(g_jump));
    int n = 0;
    const recent_item_t *it = recents_list(&n);
    for (int i = 0; i < n; ++i) {   /* newest first; the store app is not a game to jump back into */
        if (it[i].cat != REC_GAME || games_is_portmaster(it[i].path) || !find_rom(it[i].path, &g_jump.con, &g_jump.idx)) continue;
        if (games_done_path(it[i].path, it[i].ts)) continue;   /* finished: no longer the one to go on with */
        const game_rom_t *rom = &games_lib_roms(g_jump.con, NULL)[g_jump.idx];
        time_t st = games_saved_at(rom);
        g_jump.ok = 1;
        g_jump.saved = st != 0;
        games_ago(st ? st : it[i].ts, g_jump.ago, sizeof(g_jump.ago));
        break;
    }
    return &g_jump;
}

time_t games_played_at(const char *path) {
    int n = 0;
    const recent_item_t *it = recents_list(&n);
    for (int i = 0; i < n; ++i) if (it[i].cat == REC_GAME && !strcmp(it[i].path, path)) return it[i].ts;
    return 0;
}
