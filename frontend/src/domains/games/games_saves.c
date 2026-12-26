/* SPDX-License-Identifier: AGPL-3.0-only */
/* Save index: one folder read per system (games_saves.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_saves.h"
#include "domains/games/games_state.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define STEM_MAX 160

typedef struct { uint64_t h; time_t at; int count; } save_t;   /* count: slots and quick saves */
typedef struct { save_t *v; int n, ready; } index_t;
static index_t  g_ix[GAMES_CON_COUNT];
static unsigned g_gen;

unsigned games_saves_gen(void) { return g_gen; }

void games_saves_invalidate(void) {
    for (int c = 0; c < GAMES_CON_COUNT; ++c) { free(g_ix[c].v); g_ix[c] = (index_t){NULL, 0, 0}; }
    ++g_gen;
}

/* Same files root rule as retroarch.c init_dirs (states live under it). */
static const char *files_base(void) {
    const char *base = getenv("POCKET_FILES_ROOT");
    return (!base || !base[0] || access(base, W_OK) != 0) ? "/tmp/pocketos" : base;
}

static uint64_t hash(const char *s, size_t n) {
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; ++i) h = (h ^ (unsigned char)s[i]) * 1099511628211ull;
    return h;
}

/* The file name without its extension, as games_state.c names the states. */
static void stem_of(const game_rom_t *rom, char out[STEM_MAX]) {
    const char *sl = strrchr(rom->path, '/');
    snprintf(out, STEM_MAX, "%.159s", sl ? sl + 1 : rom->path);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = '\0';
}

static int by_hash(const void *a, const void *b) {
    uint64_t x = ((const save_t *)a)->h, y = ((const save_t *)b)->h;
    return x < y ? -1 : x > y;
}

/* "<stem>.state.auto" -> 0, "<stem>.state12" -> 12, anything else -1. */
static int slot_of(const char *name, size_t *stem_len) {
    size_t n = strlen(name);
    if (n > 11 && !strcmp(name + n - 11, ".state.auto")) { *stem_len = n - 11; return 0; }
    return games_state_number(name, stem_len);
}

static void build(int con) {
    index_t *ix = &g_ix[con];
    ix->ready = 1;
    char dir[480], p[800];
    snprintf(dir, sizeof(dir), "%.400s/states/%.60s", files_base(), games_lib_console(con)->folder);
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    int cap = 0;
    while ((de = readdir(d)) != NULL) {
        size_t sl = 0;
        int slot = slot_of(de->d_name, &sl);
        if (slot < 0) continue;
        time_t at = 0;
        if (slot == 0) {
            struct stat st;
            if (snprintf(p, sizeof(p), "%s/%s", dir, de->d_name) >= (int)sizeof(p) || stat(p, &st) != 0 || !S_ISREG(st.st_mode)) continue;
            at = st.st_mtime ? st.st_mtime : 1;
        }
        if (ix->n == cap) {
            save_t *v = realloc(ix->v, (size_t)(cap = cap ? cap * 2 : 32) * sizeof(*v));
            if (!v) break;
            ix->v = v;
        }
        ix->v[ix->n++] = (save_t){hash(de->d_name, sl), at, slot != 0};
    }
    closedir(d);
    if (ix->n < 2) return;
    qsort(ix->v, (size_t)ix->n, sizeof(*ix->v), by_hash);
    int w = 0;   /* a game's files become one entry */
    for (int i = 1; i < ix->n; ++i) {
        if (ix->v[i].h != ix->v[w].h) { ix->v[++w] = ix->v[i]; continue; }
        if (ix->v[i].at) ix->v[w].at = ix->v[i].at;
        ix->v[w].count += ix->v[i].count;
    }
    ix->n = w + 1;
}

static const save_t *find(const game_rom_t *rom) {
    if (!rom || rom->con >= GAMES_CON_COUNT || games_lib_console(rom->con)->launch == GAME_LAUNCH_PORT) return NULL;
    index_t *ix = &g_ix[rom->con];
    if (!ix->ready) build(rom->con);
    if (!ix->n) return NULL;
    char stem[STEM_MAX];
    stem_of(rom, stem);
    save_t key = {hash(stem, strlen(stem)), 0, 0};
    return bsearch(&key, ix->v, (size_t)ix->n, sizeof(key), by_hash);
}

time_t games_saved_at(const game_rom_t *rom) {
    const save_t *s = find(rom);
    return s ? s->at : 0;
}

int games_saved_slots(const game_rom_t *rom) {
    const save_t *s = find(rom);
    return s ? s->count : 0;
}

void games_saves_thumb_path(const game_rom_t *rom, char *out, size_t cap) {
    char stem[STEM_MAX];
    stem_of(rom, stem);
    snprintf(out, cap, "%.400s/states/%.60s/%.159s.state.auto.thumb", files_base(), games_lib_console(rom->con)->folder, stem);
}
