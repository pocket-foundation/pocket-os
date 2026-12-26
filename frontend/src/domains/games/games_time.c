/* SPDX-License-Identifier: AGPL-3.0-only */
/* Play time: the file, the running game's clock and the words (games_time.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_time.h"
#include "core/companion.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_days.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "core/job1.h"
#include "core/recents.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MIN_MS    10000u        /* shorter: a look, not a play */
#define STALL_MS  2000u         /* a longer gap between two loops was not play */
#define EPOCH_OK  1577836800    /* before 2020: the clock was not set */

typedef struct { char *folder, *rel; game_time_t t; } entry_t;   /* rel points into folder's block */
static entry_t *g_e;
static int      g_n, g_cap;
static int      g_ready;        /* the file was read, or there is none: it may be written */
static int      g_dirty;        /* numbers the card does not have yet */
static unsigned g_rev = 1;

static struct {
    char   folder[32], rel[384];
    Uint32 last, ms, all;       /* last loop; not yet added; this session */
    int    open, on, counted;
    int    day;                 /* the local day the new seconds belong to, 0 = clock not set */
    Uint32 day_at;              /* looked at once a second */
} g_s;

/* ---- the file ---- */

static void file_path(const char *file, char *out, size_t cap, int mk) {
    const char *root = getenv("POCKET_FILES_ROOT");
    char d[512];
    snprintf(d, sizeof(d), "%.480s/.pocketos", root && root[0] ? root : "/mnt/SD1");
    if (mk) mkdir(d, 0755);
    snprintf(out, cap, "%s/%s", d, file);
}

static entry_t *find(const char *folder, const char *rel) {
    for (int i = 0; i < g_n; ++i) if (!strcmp(g_e[i].rel, rel) && !strcmp(g_e[i].folder, folder)) return &g_e[i];
    return NULL;
}

static entry_t *find_or_add(const char *folder, const char *rel) {
    entry_t *e = find(folder, rel);
    if (e) return e;
    if (g_n == g_cap) {
        int cap = g_cap ? g_cap * 2 : 32;
        entry_t *v = realloc(g_e, (size_t)cap * sizeof(*v));
        if (!v) return NULL;
        g_e = v; g_cap = cap;
    }
    size_t a = strlen(folder) + 1, b = strlen(rel) + 1;
    char *m = malloc(a + b);
    if (!m) return NULL;
    memcpy(m, folder, a);
    memcpy(m + a, rel, b);
    g_e[g_n] = (entry_t){m, m + a, {0, 0, 0, 0}};
    return &g_e[g_n++];
}

static void drop_all(void) { while (g_n > 0) free(g_e[--g_n].folder); }

typedef struct { char path[2][560]; char *text[2]; size_t n[2]; int bad; } wjob_t;   /* totals, then days */
static void run(void *job) {
    wjob_t *j = job;
    for (int i = 0; i < 2; ++i) j->bad |= fsx_write(j->path[i], j->text[i], j->n[i], NULL, 0, 1) != 0;
}
static void drop(void *job) { wjob_t *j = job; if (j->bad) g_dirty = 1; free(j->text[0]); free(j->text[1]); }
static job1_t g_w = {.name = "play-time", .stack = 128 << 10, .size = sizeof(wjob_t), .run = run, .drop = drop};

/* A save on its way is finished first (job1_stop() would drop one that had not started). */
static void settle_job(void) {
    wjob_t j;
    while (job1_inflight(&g_w, NULL)) SDL_Delay(1);
    if (job1_take(&g_w, &j)) drop(&j);
}

static void write_out(int wait) {
    if (wait) settle_job();             /* both write the same temp file */
    if (!g_dirty || !g_ready || (dev_snapshot_active() && !getenv("POCKETOS_SNAPSHOT_STATES"))) return;
    wjob_t j = {.bad = 0};
    FILE *m = open_memstream(&j.text[0], &j.n[0]), *d = open_memstream(&j.text[1], &j.n[1]);
    for (int i = 0; m && i < g_n; ++i)
        fprintf(m, "%s\t%s\t%lld\t%d\t%lld\t%lld\n", g_e[i].folder, g_e[i].rel, g_e[i].t.secs, g_e[i].t.plays, g_e[i].t.first, g_e[i].t.last);
    if (d) games_days_write(d);
    int ok = m && d;
    if (m && fclose(m) != 0) ok = 0;
    if (d && fclose(d) != 0) ok = 0;
    file_path("playtime.tsv", j.path[0], sizeof(j.path[0]), 1);
    file_path("playdays.tsv", j.path[1], sizeof(j.path[1]), 0);
    if (ok && wait) { run(&j); g_dirty = 0; drop(&j); }
    else if (ok && job1_submit(&g_w, &j) == 0) g_dirty = 0;
    else { free(j.text[0]); free(j.text[1]); }   /* busy: still dirty, the next save has it */
}

void games_time_load(void) {
    if (g_s.open) return;
    settle_job();
    if (g_dirty) return;               /* memory knows more than the card */
    char p[560], line[1200];
    drop_all();
    ++g_rev;
    file_path("playdays.tsv", p, sizeof(p), 0);
    int days = games_days_load(p);
    file_path("playtime.tsv", p, sizeof(p), 0);
    FILE *f = fopen(p, "r");
    g_ready = (f || errno == ENOENT) && days == 0;    /* a card that can't be read keeps its files */
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char *c[6] = {line};
        int n = 1;
        line[strcspn(line, "\r\n")] = '\0';
        for (char *q = line; n < 6 && (q = strchr(q, '\t')); ) { *q++ = '\0'; c[n++] = q; }
        if (n < 6 || !c[0][0] || !c[1][0]) continue;
        game_time_t t = {atoll(c[2]), atoll(c[4]), atoll(c[5]), atoi(c[3])};
        entry_t *e = t.secs > 0 ? find_or_add(c[0], c[1]) : NULL;
        if (e) e->t = t;
    }
    if (ferror(f)) g_ready = 0;
    fclose(f);
    games_forget_apply();
}

/* ---- counting ---- */

static int add(const char *folder, const char *rel, long long secs, int plays, int day) {
    entry_t *e = find_or_add(folder, rel);
    if (!e) return -1;
    time_t now = time(NULL);
    e->t.secs += secs;
    e->t.plays += plays;
    if (now >= EPOCH_OK) { if (!e->t.first) e->t.first = now; e->t.last = now; }
    games_days_add(day, folder, rel, secs);
    g_dirty = 1;
    ++g_rev;
    return 0;
}

/* The running game's new seconds go into the list. */
static void settle(void) {
    if (!g_s.open || g_s.ms < 1000 || g_s.all < MIN_MS) return;
    if (add(g_s.folder, g_s.rel, g_s.ms / 1000, !g_s.counted, g_s.day) != 0) return;
    g_s.counted = 1;
    g_s.ms %= 1000;
}

void games_time_begin(const game_rom_t *rom) {
    const char *rel = games_lib_rel(rom);
    memset(&g_s, 0, sizeof(g_s));
    if (!rel || strpbrk(rel, "\t\r\n")) return;
    snprintf(g_s.folder, sizeof(g_s.folder), "%s", games_lib_console(rom->con)->folder);
    snprintf(g_s.rel, sizeof(g_s.rel), "%s", rel);
    g_s.day = games_days_today();
    g_s.day_at = SDL_GetTicks();
    g_s.open = 1;
    companion_tell_game(g_s.folder, g_s.rel);
}

void games_time_tick(int playing) {
    wjob_t j;
    if (job1_take(&g_w, &j)) drop(&j);
    if (!g_s.open) return;
    Uint32 now = SDL_GetTicks(), d = now - g_s.last;
    if (g_s.on && !recents_paused()) { if (d > STALL_MS) d = STALL_MS; g_s.ms += d; g_s.all += d; }
    if (now - g_s.day_at >= 1000) {   /* midnight, the clock was set, another time zone: what was played so far stays where it was */
        int day = games_days_today();
        g_s.day_at = now;
        if (day != g_s.day) { settle(); g_s.day = day; }
    }
    int paused = g_s.on && !playing;
    g_s.last = now;
    g_s.on = playing;
    if (paused) games_time_save();
}

void games_time_save(void) { settle(); write_out(0); }

void games_time_end(void) {
    if (!g_s.open) return;
    games_time_tick(0);
    settle();
    write_out(1);
    g_s.open = 0;
    companion_tell_game(NULL, NULL);
}

void games_time_shutdown(void) { games_time_end(); write_out(1); job1_stop(&g_w); }

/* It ran until a moment ago: the part before midnight goes to the day before. */
static void add_until_now(const char *folder, const char *rel, long long secs) {
    struct tm t;
    int day = games_days_today(), plays = 1;
    clock_local(&t);
    for (long long room = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec; day && secs > room; --day, room = 86400) {
        if (room > 0 && add(folder, rel, room, plays, day) == 0) { plays = 0; secs -= room; }
    }
    add(folder, rel, secs, plays, day);
}

void games_time_add(const char *path, long long secs) {
    if (secs < MIN_MS / 1000) return;
    games_lib_ensure();
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        int n = 0;
        const game_rom_t *r = games_lib_roms(c, &n);
        for (int i = 0; i < n; ++i) {
            if (strcmp(r[i].path, path) != 0) continue;
            const char *rel = games_lib_rel(&r[i]);
            if (!rel || strpbrk(rel, "\t\r\n")) return;
            add_until_now(games_lib_console(c)->folder, rel, secs);
            write_out(0);
            return;
        }
    }
}

void games_time_clear(void) {
    if (!g_ready) games_time_load();
    drop_all();
    games_days_clear();
    g_s.ms = g_s.all = 0;
    g_s.counted = 0;
    g_dirty = g_ready = 1;              /* asked for: also when the old file could not be read */
    ++g_rev;
    write_out(1);
}

void games_time_forget(const char *folder, const char *rel) {
    entry_t *e = find(folder, rel);
    if (!g_ready || !e) return;
    games_days_forget(folder, rel);
    free(e->folder);
    *e = g_e[--g_n];
    g_dirty = 1;
    ++g_rev;
    write_out(1);
}

/* ---- reading ---- */

int games_time_ready(void) { return g_ready && !g_s.open; }

int games_time_count(void) { return g_n; }
void games_time_at(int i, const char **folder, const char **rel, game_time_t *t) {
    if (folder) *folder = g_e[i].folder;
    if (rel) *rel = g_e[i].rel;
    *t = g_e[i].t;
}
int games_time_get(const char *folder, const char *rel, game_time_t *t) {
    const entry_t *e = find(folder, rel);
    if (e) *t = e->t;
    return e != NULL;
}

const game_time_t *games_time_of(const game_rom_t *rom) {
    const char *rel = games_lib_rel(rom);
    const entry_t *e = rel ? find(games_lib_console(rom->con)->folder, rel) : NULL;
    return e ? &e->t : NULL;
}

unsigned games_time_rev(void) { return g_rev; }

void games_time_text(long long secs, char *out, size_t cap) {
    long long m = secs / 60, h = m / 60;
    out[0] = '\0';
    if (m < 1) return;
    if (h < 1) snprintf(out, cap, "%lld min", m);
    else if (h >= 100 || m % 60 == 0) snprintf(out, cap, "%lld h", h);
    else snprintf(out, cap, "%lld h %lld min", h, m % 60);
}

void games_day_text(time_t when, char *out, size_t cap) {
    static const char *const mon[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    out[0] = '\0';
    if (when < EPOCH_OK) return;
    struct tm t, now;
    localtime_r(&when, &t);
    clock_local(&now);
    if (clock_valid() && now.tm_year == t.tm_year && now.tm_yday == t.tm_yday) snprintf(out, cap, "Today");
    else if (!clock_valid() || now.tm_year == t.tm_year) snprintf(out, cap, "%d %s", t.tm_mday, mon[t.tm_mon % 12]);
    else snprintf(out, cap, "%d %s %d", t.tm_mday, mon[t.tm_mon % 12], t.tm_year + 1900);
}
