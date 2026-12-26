/* SPDX-License-Identifier: AGPL-3.0-only */
/* The table of play time per local day (games_days.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_days.h"
#include "core/clock.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int day, game, secs; } pair_t;       /* sorted by day */
typedef struct { char *folder, *rel; unsigned h; } name_t;   /* rel points into folder's block */
static pair_t *g_p;
static name_t *g_g;
static int     g_n, g_cap, g_gn, g_gcap, g_since;

/* ---- calendar ---- */

static int from_civil(int y, int m, int d) {
    y -= m <= 2;
    int era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

int games_days_ymd(int day) {
    int z = day + 719468, era = z / 146097, doe = z - era * 146097;
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    return (yoe + era * 400 + (m <= 2)) * 10000 + m * 100 + d;
}

int games_days_from_ymd(int ymd) {
    int y = ymd / 10000, m = ymd / 100 % 100, d = ymd % 100;
    if (y < 2025 || y > 2200 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
    int day = from_civil(y, m, d);
    return games_days_ymd(day) == ymd ? day : 0;
}

int games_days_today(void) {
    struct tm t;
    if (!clock_valid()) return 0;
    clock_local(&t);
    return from_civil(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
}

/* ---- table ---- */

static int game(const char *folder, const char *rel, int add) {
    unsigned h = 2166136261u;
    for (const char *p = rel; *p; ++p) h = (h ^ (unsigned char)*p) * 16777619u;
    for (int i = 0; i < g_gn; ++i) if (g_g[i].h == h && !strcmp(g_g[i].rel, rel) && !strcmp(g_g[i].folder, folder)) return i;
    if (!add) return -1;
    if (g_gn == g_gcap) {
        int cap = g_gcap ? g_gcap * 2 : 32;
        name_t *v = realloc(g_g, (size_t)cap * sizeof(*v));
        if (!v) return -1;
        g_g = v; g_gcap = cap;
    }
    size_t a = strlen(folder) + 1, b = strlen(rel) + 1;
    char *m = malloc(a + b);
    if (!m) return -1;
    memcpy(m, folder, a);
    memcpy(m + a, rel, b);
    g_g[g_gn] = (name_t){m, m + a, h};
    return g_gn++;
}

static int put(int day, int gm, long long secs) {
    int i = g_n;
    while (i > 0 && g_p[i - 1].day > day) --i;                 /* nearly always the end */
    for (int k = i; k > 0 && g_p[k - 1].day == day; --k)
        if (g_p[k - 1].game == gm) { g_p[k - 1].secs += (int)secs; return 1; }
    if (g_n == g_cap) {
        int cap = g_cap ? g_cap * 2 : 256;
        pair_t *v = realloc(g_p, (size_t)cap * sizeof(*v));
        if (!v) return 0;
        g_p = v; g_cap = cap;
    }
    memmove(&g_p[i + 1], &g_p[i], (size_t)(g_n - i) * sizeof(*g_p));
    g_p[i] = (pair_t){day, gm, (int)secs};
    ++g_n;
    return 1;
}

static void bound(void) {
    int k = g_n - DAYS_MAX;
    if (k <= 0) return;
    while (k < g_n && g_p[k].day == g_p[k - 1].day) ++k;       /* whole days only */
    memmove(g_p, &g_p[k], (size_t)(g_n - k) * sizeof(*g_p));
    g_n -= k;
    if (g_n) g_since = g_p[0].day;
}

int games_days_add(int day, const char *folder, const char *rel, long long secs) {
    int gm = day > 0 && secs > 0 ? game(folder, rel, 1) : -1;
    if (gm < 0 || !put(day, gm, secs)) return 0;
    if (!g_since || day < g_since) g_since = day;
    bound();
    return 1;
}

void games_days_clear(void) {
    while (g_gn > 0) free(g_g[--g_gn].folder);
    g_n = g_since = 0;
}

void games_days_forget(const char *folder, const char *rel) {
    int gm = game(folder, rel, 0), n = 0;
    if (gm < 0) return;
    for (int i = 0; i < g_n; ++i) if (g_p[i].game != gm) g_p[n++] = g_p[i];
    g_n = n;                    /* `since` stays: those days were counted */
}

/* ---- the file ---- */

int games_days_load(const char *path) {
    games_days_clear();
    FILE *f = fopen(path, "r");
    if (!f) return errno == ENOENT ? 0 : -1;
    char *line = NULL;
    size_t cap = 0;
    int since = 0, *map = NULL, mn = 0, bad;                   /* number in the file -> game here */
    while (getline(&line, &cap, f) > 0) {
        char *a = strchr(line, '\t');
        line[strcspn(line, "\r\n")] = '\0';
        if (!a || a != strchr(line, '\t')) continue;
        *a++ = '\0';
        if (!strcmp(line, "since")) since = games_days_from_ymd(atoi(a));
        else if (!strcmp(line, "g")) {
            char *b = strchr(a, '\t'), *c = b ? strchr(b + 1, '\t') : NULL;
            int n = atoi(a);
            if (!c || c == b + 1 || !c[1] || n < 0 || n > 100000) continue;
            *c++ = '\0';
            if (n >= mn) {
                int *v = realloc(map, (size_t)(n + 64) * sizeof(*v));
                if (!v) break;
                for (map = v; mn < n + 64; ++mn) map[mn] = -1;
            }
            map[n] = game(b + 1, c, 1);
        } else if (!strcmp(line, "d")) {
            int day = games_days_from_ymd(atoi(a));
            char *p = strchr(a, '\t');
            while (day && p && *p) {
                char *e;
                long n = strtol(p + 1, &e, 10), s = *e == ':' ? strtol(e + 1, &e, 10) : 0;
                if (n >= 0 && n < mn && map[n] >= 0 && s > 0 && s < 1000000) put(day, map[n], s);
                p = strchr(e, ' ');
            }
        }
    }
    bad = ferror(f);
    fclose(f);
    free(line);
    free(map);
    g_since = since;
    if (g_n && (!g_since || g_p[0].day < g_since)) g_since = g_p[0].day;
    bound();
    return bad ? -1 : 0;
}

void games_days_write(FILE *f) {
    const char *tz = getenv("TZ");
    char *used = calloc((size_t)g_gn + 1, 1);
    if (tz && tz[0] && !strpbrk(tz, "\t\r\n")) fprintf(f, "tz\t%s\n", tz);
    if (g_since) fprintf(f, "since\t%d\n", games_days_ymd(g_since));
    for (int i = 0; used && i < g_n; ++i) used[g_p[i].game] = 1;
    for (int i = 0; i < g_gn; ++i) if (!used || used[i]) fprintf(f, "g\t%d\t%s\t%s\n", i, g_g[i].folder, g_g[i].rel);
    free(used);
    for (int i = 0; i < g_n; ++i) {
        if (!i || g_p[i].day != g_p[i - 1].day) fprintf(f, "%sd\t%d\t", i ? "\n" : "", games_days_ymd(g_p[i].day));
        else fputc(' ', f);
        fprintf(f, "%d:%d", g_p[i].game, g_p[i].secs);
    }
    if (g_n) fputc('\n', f);
}

/* ---- reading ---- */

int games_days_since(void) { return g_since; }

long long games_days_range(const char *folder, const char *rel, int from, int n, long long *out) {
    int gm = folder ? game(folder, rel, 0) : -1, lo = 0, hi = g_n;
    long long sum = 0;
    if (out) memset(out, 0, (size_t)n * sizeof(*out));
    if (folder && gm < 0) return 0;
    while (lo < hi) { int mid = (lo + hi) / 2; if (g_p[mid].day < from) lo = mid + 1; else hi = mid; }
    for (; lo < g_n && g_p[lo].day < from + n; ++lo) {
        if (folder && g_p[lo].game != gm) continue;
        sum += g_p[lo].secs;
        if (out) out[g_p[lo].day - from] += g_p[lo].secs;
    }
    return sum;
}
