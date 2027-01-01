/* SPDX-License-Identifier: AGPL-3.0-only */
/* The order of the cards of "What to play", and their reasons (games_pick.h). */
#include "domains/games/games_pick.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_genre.h"
#include "domains/games/games_jump.h"
#include "domains/games/games_look.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_saves.h"
#include "domains/games/games_time.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRESH_DAYS 14       /* played since: it is in Recents */
#define MUCH  (3 * 3600)    /* a kind you play a lot of */
#define LITTLE 3600         /* a kind you hardly play */
#define LOOK 24             /* so many of a pile are compared for the next card */

/* ---- what was shown ---- */

static unsigned *g_seen;
static int g_ns, g_cap, g_loaded, g_dirty;

static void load(void) {
    if (g_loaded) return;
    g_loaded = 1;
    char p[560], line[32];
    games_marks_path("suggested.txt", p, sizeof(p), 0);
    FILE *f = fopen(p, "r");
    while (f && fgets(line, sizeof(line), f)) { unsigned k = (unsigned)strtoul(line, NULL, 16); if (k) games_pick_seen(k); }
    if (f) fclose(f);
    g_dirty = 0;
}

static int was_seen(unsigned key) { for (int i = 0; i < g_ns; ++i) if (g_seen[i] == key) return 1; return 0; }

void games_pick_seen(unsigned key) {
    load();
    if (!key || was_seen(key)) return;
    if (g_ns == g_cap) {
        unsigned *v = realloc(g_seen, (size_t)(g_cap ? g_cap * 2 : 64) * sizeof(*v));
        if (!v) return;
        g_seen = v;
        g_cap = g_cap ? g_cap * 2 : 64;
    }
    g_seen[g_ns++] = key;
    g_dirty = 1;
}

void games_pick_forget(void) { load(); g_dirty |= g_ns > 0; g_ns = 0; }

void games_pick_save(void) {
    if (!g_dirty || (dev_snapshot_active() && !getenv("POCKETOS_SNAPSHOT_STATES"))) return;
    char p[560];
    games_marks_path("suggested.txt", p, sizeof(p), 1);
    fsx_out_t o;
    FILE *f = fsx_begin(&o, p);
    if (!f) return;
    for (int i = 0; i < g_ns; ++i) fprintf(f, "%08x\n", g_seen[i]);
    if (fsx_commit(&o, 0) == 0) g_dirty = 0;
}

/* ---- the games ---- */

typedef struct {
    pick_t   p;
    unsigned title, series;   /* the same game on another system; its first part */
    long long secs, last;     /* played, when (0 = not known) */
    unsigned short year;
    unsigned char fav, done, two, pic, seen, played;
} cand_t;

unsigned games_pick_key(const game_rom_t *rom) {
    const char *rel = games_lib_rel(rom);
    return glook_hash(rel ? rel : rom->path, (Uint32)rom->con + 77u) | 1u;
}

/* Letters and digits of the title up to `end`, as a number. */
static unsigned word_key(const char *t, size_t end) {
    unsigned h = 2166136261u;
    for (size_t i = 0; i < end && t[i]; ++i) if (isalnum((unsigned char)t[i]) || (unsigned char)t[i] >= 0x80) h = (h ^ (unsigned)tolower((unsigned char)t[i])) * 16777619u;
    return h;
}

static size_t first_part(const char *t) {   /* "Name 2 - More words" -> "Name" */
    const char *d = strstr(t, " - "), *c = strchr(t, ':');
    size_t n = d ? (size_t)(d - t) : strlen(t);
    if (c && c > t && (size_t)(c - t) < n) n = (size_t)(c - t);
    size_t k = n;
    while (k > 0 && (isdigit((unsigned char)t[k - 1]) || strchr("IVX", t[k - 1]))) --k;
    return k > 1 && k < n && t[k - 1] == ' ' ? k - 1 : n;
}

static int usable(int con) { return games_lib_rom_count(con) > 0 && !games_sys_block(con); }

static int by_title(const void *a, const void *b) {
    const cand_t *x = a, *y = b;
    if (x->title != y->title) return x->title < y->title ? -1 : 1;
    if (x->played != y->played) return y->played - x->played;
    if (x->pic != y->pic) return y->pic - x->pic;
    return x->p.ref.con != y->p.ref.con ? x->p.ref.con - y->p.ref.con : x->p.ref.idx - y->p.ref.idx;
}

/* Every game once: of one on two systems the one that was played, else the one with a picture. */
static int gather(int only, cand_t **out, long long by_genre[GENRE_COUNT + 1]) {
    int total = 0, n = 0;
    for (int c = 0; c < GAMES_CON_COUNT; ++c) total += games_lib_rom_count(c);
    cand_t *v = total ? calloc((size_t)total, sizeof(*v)) : NULL;
    *out = v;
    if (!v) return 0;
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        int m = 0, ok = usable(c) && (only < 0 || only == c);
        const game_rom_t *roms = games_lib_roms(c, &m);
        for (int i = 0; i < m; ++i) {
            const game_rom_t *rom = &roms[i];
            const game_time_t *t = games_time_of(rom);
            int g = games_genre_of(rom);
            if (t) by_genre[g] += t->secs;
            if (!ok || games_is_portmaster(rom->path)) continue;
            cand_t *k = &v[n++];
            k->p.ref = (wall_ref_t){(short)c, (short)i};
            k->p.key = games_pick_key(rom);
            k->p.genre = (unsigned char)g;
            k->p.spot = games_has_spot(rom) != 0;
            k->secs = t ? t->secs : 0;
            k->last = (long long)games_played_at(rom->path);
            if (t && t->last > k->last) k->last = t->last;
            if (k->p.spot && (long long)games_saved_at(rom) > k->last) k->last = (long long)games_saved_at(rom);
            k->played = k->secs > 0 || k->last > 0 || k->p.spot;
            k->year = rom->year;
            k->fav = rom->favorite;
            k->done = rom->finished;
            k->two = strpbrk(rom->players, "23456789") != NULL;
            k->pic = rom->image && rom->image[0];
            k->title = word_key(rom->title, sizeof(rom->title));
            k->series = word_key(rom->title, first_part(rom->title));
        }
    }
    qsort(v, (size_t)n, sizeof(*v), by_title);
    int m = 0;
    for (int i = 0; i < n; ++i) if (!m || v[m - 1].title != v[i].title) v[m++] = v[i];
    return m;
}

int games_pick_any(int con) { return usable(con) && games_wall_game_count(con) > 0; }

/* ---- piles and order ---- */

static unsigned g_rnd;
static int rnd(int n) { g_rnd ^= g_rnd << 13; g_rnd ^= g_rnd >> 17; g_rnd ^= g_rnd << 5; return (int)(g_rnd % (unsigned)n); }

static int recent(const cand_t *k, long long now) { return now && k->last && now - k->last < FRESH_DAYS * 86400LL; }

typedef struct { int first, second, any, oldest, kinds[GENRE_COUNT + 1]; const long long *secs; } taste_t;

static void sort_out(cand_t *k, const taste_t *t) {
    int g = k->p.genre;
    if (k->p.spot)       { k->p.pile = PICK_LEFT;   k->p.why = WHY_LEFT; }
    else if (k->played)  { k->p.pile = PICK_AGAIN;  k->p.why = WHY_AGAIN; }
    else if (k->fav)     { k->p.pile = PICK_FAV;    k->p.why = WHY_FAV; }
    else if (!t->any) {   /* nobody played yet: other facts */
        k->p.pile = PICK_REST;
        k->p.why = k->year && k->year <= t->oldest + 1 ? WHY_OLDEST : g != GENRE_NONE && t->kinds[g] == 1 ? WHY_ONLY : k->two ? WHY_TWO : WHY_RANDOM;
    }
    else if (g == t->first || g == t->second) { k->p.pile = PICK_KIND; k->p.why = WHY_KIND; }
    else if (g != GENRE_NONE && t->secs[g] < LITTLE) { k->p.pile = PICK_CHANGE; k->p.why = WHY_CHANGE; }
    else                 { k->p.pile = PICK_REST;   k->p.why = WHY_NEW; }
}

/* One from each pile in turn, onto the end of out; seen: those that were shown or those that were not. */
static int turns(cand_t *v, int n, int seen, pick_t *out, int at, cand_t **hist) {
    static const unsigned char TURN[PICK_PILES] = {PICK_KIND, PICK_LEFT, PICK_REST, PICK_FAV, PICK_CHANGE, PICK_AGAIN};
    int head[PICK_PILES], end[PICK_PILES], left = 0, t = rnd(PICK_PILES);
    cand_t **q = malloc((size_t)n * sizeof(*q));
    if (!q) return at;
    for (int p = 0; p < PICK_PILES; ++p) {
        head[p] = left;
        for (int i = 0; i < n; ++i) if (v[i].p.pile == p && v[i].seen == seen) q[left++] = &v[i];
        end[p] = left;
        for (int i = end[p] - 1; i > head[p]; --i) { int j = head[p] + rnd(i - head[p] + 1); cand_t *x = q[i]; q[i] = q[j]; q[j] = x; }
    }
    while (left > 0) {
        int p = TURN[t++ % PICK_PILES], best = 0, score = 1 << 20;
        if (head[p] == end[p]) continue;
        const cand_t *a = at > 0 ? hist[at - 1] : NULL, *b = at > 1 ? hist[at - 2] : NULL;
        for (int i = head[p]; i < end[p] && i < head[p] + LOOK; ++i) {
            const cand_t *k = q[i];
            int s = (a && a->p.ref.con == k->p.ref.con ? 8 : 0) + (b && b->p.ref.con == k->p.ref.con ? 2 : 0) + (a && a->p.genre == k->p.genre && k->p.genre != GENRE_NONE ? 3 : 0);
            for (int j = at - 1; j >= 0 && j >= at - 6; --j) if (hist[j]->series == k->series) { s += 6; break; }
            if (!k->pic) { if (!at) s += 9; for (int j = at - 1; j >= 0 && j >= at - 4; --j) if (!hist[j]->pic) { s += 9; break; } }
            if (s < score) { score = s; best = i; }
        }
        cand_t *k = q[best];
        q[best] = q[head[p]];
        q[head[p]++] = k;
        hist[at] = k;
        out[at++] = k->p;
        --left;
    }
    free(q);
    return at;
}

/* Of the cards just seen none comes back among the first five, and never the last one first. */
static void keep_late(pick_t *v, int n, const unsigned *late, int nl) {
    for (int i = 0, j = 5; i < 5 && i < n; ++i) {
        int is = 0;
        for (int k = 0; k < nl; ++k) is |= v[i].key == late[k];
        if (!is) continue;
        for (; j < n; ++j) { int l = 0; for (int k = 0; k < nl; ++k) l |= v[j].key == late[k]; if (!l) break; }
        if (j >= n) break;
        pick_t x = v[i]; v[i] = v[j]; v[j++] = x;
    }
    if (nl && n > 1 && v[0].key == late[nl - 1]) { pick_t x = v[0]; v[0] = v[n - 1]; v[n - 1] = x; }
}

int games_pick_deal(int con, unsigned seed, const unsigned *late, int nl, pick_t **out) {
    long long secs[GENRE_COUNT + 1] = {0}, now = clock_valid() ? (long long)clock_now() : 0;
    cand_t *v;
    taste_t t = {.first = -1, .second = -1, .oldest = 9999, .secs = secs};
    load();
    g_rnd = seed ? seed : 1;
    *out = NULL;
    int n = gather(con, &v, secs), m = 0, old = 0;
    for (int g = 0; g < GENRE_COUNT; ++g) {
        if (secs[g] < MUCH) continue;
        if (t.first < 0 || secs[g] > secs[t.first]) { t.second = t.first; t.first = g; }
        else if (t.second < 0 || secs[g] > secs[t.second]) t.second = g;
    }
    for (int i = 0; i < n; ++i) {
        t.any |= v[i].played;
        ++t.kinds[v[i].p.genre];
        if (v[i].year && v[i].year < t.oldest) t.oldest = v[i].year;
    }
    for (int g = 0; g <= GENRE_COUNT; ++g) t.any |= secs[g] > 0;
    for (int i = 0; i < n; ++i) if (!v[i].done) { v[m] = v[i]; old += !recent(&v[m], now); ++m; }
    if (m >= 10 && old >= 5) { n = m; m = 0; for (int i = 0; i < n; ++i) if (!recent(&v[i], now)) v[m++] = v[i]; }
    int unseen = 0;
    for (int i = 0; i < m; ++i) { sort_out(&v[i], &t); v[i].seen = (unsigned char)was_seen(v[i].p.key); unseen += !v[i].seen; }
    if (!unseen && m) {   /* all were shown: a new round (of this system, or of all) */
        if (con < 0) games_pick_forget();
        for (int i = 0; i < m; ++i) v[i].seen = 0;
    }
    pick_t *d = malloc((size_t)(m + 1) * sizeof(*d));
    cand_t **hist = malloc((size_t)(m + 1) * sizeof(*hist));
    int at = 0;
    if (d && hist) {
        at = turns(v, m, 0, d, 0, hist);
        at = turns(v, m, 1, d, at, hist);
        keep_late(d, at, late, nl);
        *out = d;
    } else free(d);
    free(hist);
    free(v);
    return at;
}

/* ---- words ---- */

static const char *month_of(long long when, char *out, size_t cap) {   /* "May", "May 2025" when it was another year; "" = not known */
    static const char *const M[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    struct tm a, b;
    time_t t = (time_t)when;
    out[0] = '\0';
    if (!clock_valid() || when < CLOCK_VALID_EPOCH || !localtime_r(&t, &a)) return out;
    clock_local(&b);
    if (a.tm_year == b.tm_year) snprintf(out, cap, "%s", M[a.tm_mon % 12]);
    else snprintf(out, cap, "%s %d", M[a.tm_mon % 12], a.tm_year + 1900);
    return out;
}

void games_pick_why(const pick_t *p, char *out, size_t cap) {
    const game_rom_t *rom = games_wall_rom(&p->ref);
    const game_time_t *t = games_time_of(rom);
    char m[32], d[24] = "";
    long long last = (long long)games_played_at(rom->path), secs = t ? t->secs : 0;
    if (t && t->last > last) last = t->last;
    if (p->spot && (long long)games_saved_at(rom) > last) last = (long long)games_saved_at(rom);
    month_of(last, m, sizeof(m));
    if (secs >= 3600) snprintf(d, sizeof(d), "%lld h", (secs + 1800) / 3600);
    else if (secs >= 60) snprintf(d, sizeof(d), "%lld min", secs / 60);
    switch ((pick_why_t)p->why) {
    case WHY_LEFT:   snprintf(out, cap, "You left off%s%s%s%s", m[0] ? " in " : "", m, d[0] ? m[0] ? ", after " : " after " : "", d); break;
    case WHY_FAV:    snprintf(out, cap, "A favorite you haven't started"); break;
    case WHY_KIND:   snprintf(out, cap, "You play a lot of %s", games_genre_many(p->genre)); break;
    case WHY_CHANGE: snprintf(out, cap, "For a change: %s", games_genre_one(p->genre)); break;
    case WHY_AGAIN:  if (m[0]) snprintf(out, cap, "You last played it in %s", m); else snprintf(out, cap, "You played it before"); break;
    case WHY_NEW:    snprintf(out, cap, "Not played yet"); break;
    case WHY_OLDEST: snprintf(out, cap, "One of your oldest, from %u", rom->year); break;
    case WHY_ONLY:   { const char *g = strchr(games_genre_one(p->genre), ' '); snprintf(out, cap, "Your only%s", g ? g : ""); break; }
    case WHY_TWO:    snprintf(out, cap, "For two players"); break;
    case WHY_NOW:    snprintf(out, cap, "You just played it"); break;
    default:         snprintf(out, cap, "Picked at random"); break;
    }
}

void games_pick_line(const pick_t *p, char *out, size_t cap) {
    const game_rom_t *rom = games_wall_rom(&p->ref);
    char g[64] = "", y[8] = "";
    if (rom->genre && p->why != WHY_KIND && p->why != WHY_CHANGE && p->why != WHY_ONLY) snprintf(g, sizeof(g), "%.60s", rom->genre);
    char *b = strstr(g, " (");
    if (b) *b = '\0';
    if (g[0] >= 'a' && g[0] <= 'z') g[0] = (char)(g[0] - 32);
    if (rom->year && p->why != WHY_OLDEST) snprintf(y, sizeof(y), "%u", rom->year);
    snprintf(out, cap, "%s%s%s", g, g[0] && y[0] ? " \xC2\xB7 " : "", y);
}
