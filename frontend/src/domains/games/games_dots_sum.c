/* SPDX-License-Identifier: AGPL-3.0-only */
/* What was played of each system, for the shelf and the lists of the new look (games_dots.h). One pass over the play
 * record, the history and the library in memory when one of them changed; no file is read. */
#include "core/recents.h"
#include "domains/games/games_dots.h"
#include "domains/games/games_jump.h"
#include "domains/games/games_look.h"
#include "domains/games/games_time.h"

#include <stdlib.h>
#include <string.h>

typedef struct { Uint32 h; const char *rel; int con; long long secs, last; } rec_t;   /* rel NULL: a free place */
static rec_t   *g_t;
static unsigned g_size;       /* a power of two, at least twice the records */
static gd_sum_t g_sum[GAMES_CON_COUNT];
static unsigned g_lib, g_time, g_rec;
static int      g_ready;

static rec_t *place(int con, const char *rel) {
    Uint32 h = glook_hash(rel, (Uint32)con * 977u);
    for (unsigned i = h & (g_size - 1);; i = (i + 1) & (g_size - 1)) {
        rec_t *e = &g_t[i];
        if (!e->rel) { e->h = h; return e; }
        if (e->h == h && e->con == con && !strcmp(e->rel, rel)) return e;
    }
}

static void put(int con, const char *rel, long long secs, long long last) {
    rec_t *e = place(con, rel);
    e->rel = rel; e->con = con;
    if (secs > e->secs) e->secs = secs;
    if (last > e->last) e->last = last;
}

/* Last played first; without a date by how long. */
static int before(const rec_t *a, long long last, long long secs) { return a->last != last ? a->last > last : a->secs > secs; }

static void count(int con) {
    gd_sum_t *s = &g_sum[con];
    long long last[GD_BEST], secs[GD_BEST];
    int n = 0;
    const game_rom_t *roms = games_lib_roms(con, &n);
    for (int i = 0; i < n; ++i) {
        if (games_is_portmaster(roms[i].path)) continue;
        ++s->games;
        const char *rel = games_lib_rel(&roms[i]);
        const rec_t *e = rel ? place(con, rel) : NULL;
        if (!e || !e->rel) continue;
        ++s->played;
        int at = s->nbest;
        while (at > 0 && before(e, last[at - 1], secs[at - 1])) --at;
        if (at == GD_BEST) continue;
        if (s->nbest < GD_BEST) ++s->nbest;
        for (int j = s->nbest - 1; j > at; --j) { s->best[j] = s->best[j - 1]; last[j] = last[j - 1]; secs[j] = secs[j - 1]; }
        s->best[at] = (short)i; last[at] = e->last; secs[at] = e->secs;
    }
    s->last = s->nbest ? last[0] : 0;
}

static void work(void) {
    if (g_ready && g_lib == games_lib_gen() && g_time == games_time_rev() && g_rec == recents_rev()) return;
    wall_ref_t ref[RECENTS_MAX];
    int nt = games_time_count(), nr = games_jump_recent(ref, RECENTS_MAX);
    g_ready = 1; g_lib = games_lib_gen(); g_time = games_time_rev(); g_rec = recents_rev();
    memset(g_sum, 0, sizeof(g_sum));
    free(g_t);
    for (g_size = 64; g_size < 2u * (unsigned)(nt + nr + 1);) g_size *= 2;
    g_t = calloc(g_size, sizeof(*g_t));
    if (!g_t) return;
    for (int i = 0; i < nt; ++i) {
        const char *folder, *rel;
        game_time_t t;
        games_time_at(i, &folder, &rel, &t);
        int con = games_sys_find(folder);
        if (con >= 0) put(con, rel, t.secs, t.last);
    }
    for (int i = 0; i < nr; ++i) {
        const game_rom_t *rom = games_wall_rom(&ref[i]);
        const char *rel = games_lib_rel(rom);
        if (rel) put(rom->con, rel, 0, games_played_at(rom->path));
    }
    for (int c = 0; c < GAMES_CON_COUNT; ++c) count(c);
}

const gd_sum_t *gd_sum(int con) { work(); return &g_sum[con]; }

long long gd_secs(const game_rom_t *rom) {
    work();
    const char *rel = g_t ? games_lib_rel(rom) : NULL;
    const rec_t *e = rel ? place(rom->con, rel) : NULL;
    return e && e->rel ? e->secs : 0;
}
