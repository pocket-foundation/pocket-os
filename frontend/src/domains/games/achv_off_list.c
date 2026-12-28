/* SPDX-License-Identifier: AGPL-3.0-only */
/* The list of looked-at game files for the offline achievements (achv_off_list.h), sorted by key. */
#include "domains/games/achv_off_list.h"
#include "domains/games/achv_data.h"
#include "core/achv_account.h"
#include "core/fsx.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAX_FILES 20000
static aol_t *g_v;
static int    g_n, g_cap, g_dirty;
static char   g_user[64];

uint64_t aol_key(const char *folder, const char *path) {
    char k[80];
    achv_key(folder, path, k, sizeof(k));
    const char *d = strrchr(k, '-');
    return d ? strtoull(d + 1, NULL, 16) : 0;
}

static int spot(uint64_t key) {   /* where it is or belongs */
    int a = 0, b = g_n;
    while (a < b) { int m = (a + b) / 2; if (g_v[m].key < key) a = m + 1; else b = m; }
    return a;
}

aol_t *aol_find(uint64_t key) { int i = spot(key); return i < g_n && g_v[i].key == key ? &g_v[i] : NULL; }

aol_t *aol_add(uint64_t key) {
    int i = spot(key);
    if (i < g_n && g_v[i].key == key) return &g_v[i];
    if (g_n >= MAX_FILES) return NULL;
    if (g_n == g_cap) {
        aol_t *w = realloc(g_v, (size_t)(g_cap + 512) * sizeof(*w));
        if (!w) return NULL;
        g_v = w; g_cap += 512;
    }
    memmove(g_v + i + 1, g_v + i, (size_t)(g_n - i) * sizeof(*g_v));
    memset(&g_v[i], 0, sizeof(*g_v));
    g_v[i].key = key; g_v[i].st = 'h';
    ++g_n; g_dirty = 1;
    return &g_v[i];
}

void aol_touch(void) { g_dirty = 1; }
void aol_free(void) { free(g_v); g_v = NULL; g_n = g_cap = g_dirty = 0; }

static void path_of(char *out, size_t cap) {
    snprintf(out, cap, "%.560s/offline", achv_dir());
    mkdir(out, 0755);
    snprintf(out, cap, "%.560s/offline/games.tsv", achv_dir());
}

void aol_load(const char *user) {
    char p[640], line[160], u[64] = "";
    aol_free();
    str_copy(g_user, sizeof(g_user), user);
    path_of(p, sizeof(p));
    FILE *f = fopen(p, "re");
    if (!f) return;
    int mine = fgets(line, sizeof(line), f) && sscanf(line, "1\t%63[^\t\r\n]", u) == 1 && !strcmp(u, user);
    while (fgets(line, sizeof(line), f)) {
        aol_t e = {0};
        if (sscanf(line, "%" SCNx64 "\t%c\t%" SCNu32 "\t%" SCNu32 "\t%" SCNu32 "\t%32[0-9a-f-]", &e.key, &e.st, &e.size, &e.mtime, &e.game, e.hash) != 6 || !strchr("nuehr", e.st)) continue;
        if (e.hash[0] == '-') e.hash[0] = '\0';
        if (!mine && e.st == 'r') e.st = 'h';
        aol_t *o = aol_add(e.key);   /* in order in the file: added at the end */
        if (!o) break;
        *o = e;
    }
    fclose(f);
    g_dirty = !mine;
}

void aol_save(void) {
    char p[640];
    fsx_out_t o;
    if (!g_dirty) return;
    path_of(p, sizeof(p));
    FILE *f = fsx_begin(&o, p);
    if (!f) return;
    fprintf(f, "1\t%s\n", g_user);
    for (int i = 0; i < g_n; ++i)
        fprintf(f, "%016" PRIx64 "\t%c\t%" PRIu32 "\t%" PRIu32 "\t%" PRIu32 "\t%s\n", g_v[i].key, g_v[i].st, g_v[i].size, g_v[i].mtime, g_v[i].game, g_v[i].hash[0] ? g_v[i].hash : "-");
    if (fsx_commit(&o, 0) == 0) g_dirty = 0;
}
