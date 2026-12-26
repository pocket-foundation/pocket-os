/* SPDX-License-Identifier: AGPL-3.0-only */
/* Sums and lists of play time (games_stats.h). */
#include "domains/games/games_stats.h"
#include "domains/games/games_days.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void games_stats_sums(game_sums_t *s) {
    int today = games_days_today(), since = games_days_since();
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < games_time_count(); ++i) {
        game_time_t t;
        games_time_at(i, NULL, NULL, &t);
        s->total += t.secs;
        s->games += t.secs >= 60;
    }
    s->finished = games_done_count();
    s->clock = today != 0;
    if (since) s->day0 = games_days_ymd(since);
    if (!today || !since || since > today) return;
    s->span = today - since + 1 > STATS_WEEK ? STATS_WEEK : today - since + 1;
    s->week = games_days_range(NULL, NULL, today - STATS_WEEK + 1, STATS_WEEK, NULL);
    s->today = games_days_range(NULL, NULL, today, 1, NULL);
}

long long games_stats_days(const char *folder, const char *rel, int n, long long *out) {
    int today = games_days_today();
    if (today) return games_days_range(rel ? folder : NULL, rel, today - n + 1, n, out);
    memset(out, 0, (size_t)n * sizeof(*out));
    return 0;
}

static int more(long long a, long long b) { return (a < b) - (a > b); }
static int by_name(const game_stat_t *a, const game_stat_t *b) {
    int c = strcasecmp(a->title, b->title);
    if (!c) c = strcmp(a->folder, b->folder);
    return c ? c : strcmp(a->rel, b->rel);
}
static int by_most(const void *x, const void *y) {
    const game_stat_t *a = x, *b = y;
    int c = more(a->secs, b->secs);
    return c ? c : by_name(a, b);
}
static int by_last(const void *x, const void *y) {
    const game_stat_t *a = x, *b = y;
    int c = more(a->last, b->last);
    return c ? c : by_most(x, y);
}
static int by_done(const void *x, const void *y) {
    const game_stat_t *a = x, *b = y;
    int c = more(a->done_when, b->done_when);
    return c ? c : by_name(a, b);
}

static unsigned hash(const char *folder, const char *rel) {
    unsigned h = 2166136261u;
    for (; *folder; ++folder) h = (h ^ (unsigned char)*folder) * 16777619u;
    for (h *= 31u; *rel; ++rel) h = (h ^ (unsigned char)*rel) * 16777619u;
    return h ^ h >> 15;
}

/* Finds the library's row of every game with one pass over the library. */
static void match(game_stat_t *v, int n) {
    unsigned cap = 64;
    while (cap < (unsigned)n * 2) cap *= 2;
    int *slot = calloc(cap, sizeof(*slot));   /* index + 1 */
    if (!slot) return;
    for (int i = 0; i < n; ++i) {
        unsigned k = hash(v[i].folder, v[i].rel) & (cap - 1);
        while (slot[k]) k = (k + 1) & (cap - 1);
        slot[k] = i + 1;
    }
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        int rn = 0;
        const game_rom_t *r = games_lib_roms(c, &rn);
        const char *folder = games_lib_console(c)->folder;
        for (int i = 0; i < rn; ++i) {
            const char *rel = games_lib_rel(&r[i]);
            for (unsigned k = rel ? hash(folder, rel) & (cap - 1) : 0; rel && slot[k]; k = (k + 1) & (cap - 1)) {
                game_stat_t *s = &v[slot[k] - 1];
                if (s->rom || strcmp(s->rel, rel) || strcmp(s->folder, folder)) continue;
                s->rom = &r[i];
                break;
            }
        }
    }
    free(slot);
}

int games_stats_list(stats_sort_t sort, game_stat_t **out) {
    int n = 0, tn = games_time_count(), dn = games_done_count(), all = sort == STATS_DONE ? dn : tn;
    game_stat_t *v = *out = calloc((size_t)all + 1, sizeof(*v));
    if (!v) return 0;
    for (int i = 0; i < all; ++i) {
        game_stat_t *s = &v[n];
        game_time_t t = {0, 0, 0, 0};
        const game_done_t *d;
        if (sort == STATS_DONE) {
            d = games_done_at(i);
            s->folder = d->folder; s->rel = d->rel;
            games_time_get(s->folder, s->rel, &t);
        } else {
            games_time_at(i, &s->folder, &s->rel, &t);
            if (t.secs < 60) continue;
            d = dn ? games_done_of(s->folder, s->rel) : NULL;
        }
        s->secs = t.secs; s->first = t.first; s->last = t.last; s->plays = t.plays;
        if (d) { s->done = 1; s->done_when = d->when; s->done_secs = d->secs; }
        ++n;
    }
    match(v, n);
    for (int i = 0; i < n; ++i) {
        if (v[i].rom) snprintf(v[i].title, sizeof(v[i].title), "%s", v[i].rom->title);
        else games_lib_title(v[i].rel, v[i].title, sizeof(v[i].title));
    }
    qsort(v, (size_t)n, sizeof(*v), sort == STATS_MOST ? by_most : sort == STATS_LAST ? by_last : by_done);
    return n;
}

int games_stats_forget(const char *folder, const char *rel) {
    char f[64], r[400];
    snprintf(f, sizeof(f), "%s", folder);   /* the caller's strings may be the entry that goes */
    snprintf(r, sizeof(r), "%s", rel);
    int rc = games_done_of(f, r) ? games_done_set(f, r, 0) : 0;
    games_time_forget(f, r);
    return rc;
}
