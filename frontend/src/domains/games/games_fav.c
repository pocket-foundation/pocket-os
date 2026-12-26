/* SPDX-License-Identifier: AGPL-3.0-only */
/* Favorites file and the favorites tab's list (games_fav.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_fav.h"
#include "domains/games/games_marks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct { char *folder, *rel; int on; } fav_t;   /* rel points into folder's block */
static fav_t *g_fav;
static int    g_n, g_cap;

static wall_ref_t *g_list;   /* the tab's list */
static int         g_ln = -1;

static int add(const char *folder, const char *rel, int on) {
    if (g_n == g_cap) {
        fav_t *v = realloc(g_fav, (size_t)(g_cap ? g_cap * 2 : 32) * sizeof(*v));
        if (!v) return -1;
        g_fav = v;
        g_cap = g_cap ? g_cap * 2 : 32;
    }
    size_t a = strlen(folder) + 1, b = strlen(rel) + 1;
    char *m = malloc(a + b);
    if (!m) return -1;
    memcpy(m, folder, a);
    memcpy(m + a, rel, b);
    g_fav[g_n++] = (fav_t){m, m + a, on};
    return 0;
}

static fav_t *find(const char *folder, const char *rel) {
    for (int i = 0; i < g_n; ++i) if (!strcmp(g_fav[i].rel, rel) && !strcmp(g_fav[i].folder, folder)) return &g_fav[i];
    return NULL;
}

static void load(void) {
    while (g_n > 0) free(g_fav[--g_n].folder);
    char p[560], line[1200];
    games_marks_path("favorites.tsv", p, sizeof(p), 0);
    FILE *f = fopen(p, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *a = strchr(line, '\t'), *b = a ? strrchr(a + 1, '\t') : NULL;
        if (!b || a == line || b == a + 1) continue;
        *a = *b = '\0';
        fav_t *old = find(line, a + 1);
        if (old) old->on = b[1] == '1';
        else add(line, a + 1, b[1] == '1');
    }
    fclose(f);
}

void games_fav_apply(void) {
    load();
    g_ln = -1;
    for (int i = 0; i < g_n; ++i) {
        int con = games_sys_find(g_fav[i].folder), n = 0;
        const game_rom_t *roms = games_lib_roms(con, &n);
        size_t rl = strlen(g_fav[i].rel);
        for (int k = 0; k < n; ++k) {
            size_t pl = strlen(roms[k].path);
            if (pl <= rl || strcmp(roms[k].path + pl - rl, g_fav[i].rel) != 0) continue;
            const char *rel = games_lib_rel(&roms[k]);
            if (rel && !strcmp(rel, g_fav[i].rel)) games_lib_set_fav(con, k, g_fav[i].on);
        }
    }
}

int games_fav_set(int con, int idx, int on) {
    int n = 0;
    const game_rom_t *roms = games_lib_roms(con, &n);
    const char *rel = idx >= 0 && idx < n ? games_lib_rel(&roms[idx]) : NULL, *folder = games_lib_console(con)->folder;
    if (!rel || strpbrk(rel, "\t\r\n")) return -1;
    if (games_marks_edit("favorites.tsv", folder, rel, on ? "1" : "0") != 0) return -1;
    fav_t *e = find(folder, rel);
    if (e) e->on = on;
    else add(folder, rel, on);
    games_lib_set_fav(con, idx, on);
    return 0;
}

static int by_title(const void *a, const void *b) {
    const wall_ref_t *x = a, *y = b;
    int c = strcasecmp(games_lib_roms(x->con, NULL)[x->idx].title, games_lib_roms(y->con, NULL)[y->idx].title);
    return c ? c : (x->con != y->con ? x->con - y->con : x->idx - y->idx);
}

void games_fav_relist(void) { g_ln = -1; }

int games_fav_lists(int con) {
    for (int i = 0; i < g_ln; ++i) if (g_list[i].con == con) return 1;
    return 0;
}

int games_fav_collect(wall_ref_t *out, int cap) {
    if (g_ln < 0) {
        g_ln = 0;
        free(g_list);
        int want = games_lib_fav_count();
        g_list = want ? malloc((size_t)want * sizeof(*g_list)) : NULL;
        for (int c = 0; g_list && c < GAMES_CON_COUNT; ++c) {
            int n = 0;
            const game_rom_t *roms = games_lib_roms(c, &n);
            for (int i = 0; i < n && g_ln < want; ++i)
                if (roms[i].favorite) g_list[g_ln++] = (wall_ref_t){(short)c, (short)i};
        }
        if (g_ln > 1) qsort(g_list, (size_t)g_ln, sizeof(*g_list), by_title);
    }
    int n = g_ln < cap ? g_ln : cap;
    if (n > 0) memcpy(out, g_list, (size_t)n * sizeof(*out));
    return n;
}
