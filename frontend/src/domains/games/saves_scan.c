/* SPDX-License-Identifier: AGPL-3.0-only */
/* Reads and deletes save states for the save states app (saves_scan.h). */
#define _DEFAULT_SOURCE   /* strdup */
#include "domains/games/saves_scan.h"
#include "core/dev_mode.h"
#include "core/job1.h"
#include "domains/games/games_jump.h"
#include "domains/games/games_state.h"
#include "domains/games/retroarch.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

enum { JOB_READ = 1, JOB_DELETE };
typedef struct {
    int          kind;
    char         root[420];
    save_set_t   set;            /* JOB_READ: the result */
    char       **path;           /* JOB_DELETE: n state files */
    int          n, gone;
    long long    freed;
} job_t;

static save_set_t g_set;
static int        g_ready, g_again, g_by_last;
static unsigned   g_gen;   /* games_lib_gen() the rom pointers belong to */

static void set_free(save_set_t *s) {
    for (int i = 0; i < s->n; ++i) { free(s->v[i].folder); free(s->v[i].stem); free(s->v[i].f); }
    free(s->v);
    memset(s, 0, sizeof(*s));
}

static void drop(void *p) {
    job_t *j = p;
    set_free(&j->set);
    for (int i = 0; i < j->n; ++i) free(j->path[i]);
    free(j->path);
    j->path = NULL; j->n = 0;
}

/* ---- worker ---- */

typedef struct { char *stem; save_file_t f; } one_t;

/* "<stem>.state..." -> its slot, -1 = not a save state (a picture, a half file). */
static int slot_of(const char *name, size_t *len) {
    static const struct { const char *ext; int slot; } k[] = {
        {".state.auto", GST_AUTO}, {".state.reset", GST_RESET}, {".state.cheats", GST_CHEATS}, {".state.fresh", GST_FRESH}};
    size_t n = strlen(name);
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i) {
        size_t e = strlen(k[i].ext);
        if (n > e && !strcmp(name + n - e, k[i].ext)) { *len = n - e; return k[i].slot; }
    }
    int num = games_state_number(name, len);
    return num < 0 ? -1 : num >= GST_SLOTS ? GST_QUICK + num : num;
}

static int by_stem(const void *a, const void *b) {
    const one_t *x = a, *y = b;
    int c = strcmp(x->stem, y->stem);
    return c ? c : (y->f.slot > x->f.slot) - (y->f.slot < x->f.slot);   /* quick saves: newest number first */
}

static int by_time(const void *a, const void *b) {
    const save_file_t *x = a, *y = b;
    return x->at != y->at ? (x->at < y->at ? 1 : -1) : x->slot - y->slot;
}

/* Newest first. Quick saves keep the order of their numbers, whatever the clock said; the rest go in by time. */
static void order(save_file_t *f, int n) {
    int q = 0;
    while (q < n && f[q].slot >= GST_QUICK) ++q;   /* by_stem put them first */
    qsort(f + q, (size_t)(n - q), sizeof(*f), by_time);
    save_file_t *o = malloc((size_t)n * sizeof(*o));
    if (!o) return;
    for (int i = 0, a = 0, b = q; i < n; ++i) o[i] = b >= n || (a < q && f[a].at >= f[b].at) ? f[a++] : f[b++];
    memcpy(f, o, (size_t)n * sizeof(*f));
    free(o);
}

static void add_game(save_set_t *s, int *cap, const char *folder, one_t *v, int n) {
    if (s->n == *cap) {
        save_game_t *g = realloc(s->v, (size_t)(*cap + 64) * sizeof(*g));
        if (!g) return;
        s->v = g; *cap += 64;
    }
    save_game_t *g = &s->v[s->n];
    memset(g, 0, sizeof(*g));
    g->folder = strdup(folder);
    g->stem = strdup(v[0].stem);
    g->f = malloc((size_t)n * sizeof(*g->f));
    if (!g->folder || !g->stem || !g->f) { free(g->folder); free(g->stem); free(g->f); return; }
    for (int i = 0; i < n; ++i) { g->f[i] = v[i].f; g->bytes += v[i].f.bytes; if (v[i].f.at > g->last) g->last = v[i].f.at; }
    g->n = n;
    order(g->f, n);
    s->saves += n;
    s->bytes += g->bytes;
    ++s->n;
}

static void read_dir(save_set_t *s, int *cap, const char *dir, const char *folder) {
    DIR *d = opendir(dir);
    if (!d) return;
    one_t *v = NULL;
    int n = 0, vc = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        char p[900], t[910];
        size_t len = 0;
        struct stat st, tst;
        int slot = slot_of(de->d_name, &len);
        if (slot < 0 || snprintf(p, sizeof(p), "%s/%s", dir, de->d_name) >= (int)sizeof(p)) continue;
        if (stat(p, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        if (n == vc) {
            one_t *w = realloc(v, (size_t)(vc + 256) * sizeof(*w));
            if (!w) break;
            v = w; vc += 256;
        }
        v[n].stem = strndup(de->d_name, len);
        if (!v[n].stem) break;
        snprintf(t, sizeof(t), "%s.thumb", p);
        v[n].f = (save_file_t){slot, (long long)st.st_size + (stat(t, &tst) == 0 ? (long long)tst.st_size : 0), st.st_mtime};
        ++n;
    }
    closedir(d);
    if (n) qsort(v, (size_t)n, sizeof(*v), by_stem);
    for (int i = 0, j; i < n; i = j) {
        for (j = i + 1; j < n && !strcmp(v[j].stem, v[i].stem); ) ++j;
        add_game(s, cap, folder, v + i, j - i);
    }
    for (int i = 0; i < n; ++i) free(v[i].stem);
    free(v);
}

static void job_read(job_t *j) {
    char dir[440], sub[740];
    int cap = 0;
    snprintf(dir, sizeof(dir), "%s/states", j->root);
    read_dir(&j->set, &cap, dir, "");   /* the old flat files */
    DIR *d = opendir(dir);
    struct dirent *de;
    struct stat st;
    while (d && (de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.' || snprintf(sub, sizeof(sub), "%s/%s", dir, de->d_name) >= (int)sizeof(sub)) continue;
        if (stat(sub, &st) == 0 && S_ISDIR(st.st_mode)) read_dir(&j->set, &cap, sub, de->d_name);
    }
    if (d) closedir(d);
    struct statvfs v;
    j->set.free_bytes = statvfs(j->root, &v) == 0 ? (long long)v.f_bavail * (long long)v.f_frsize : -1;
}

static void job_delete(job_t *j) {
    char t[960];
    struct stat st;
    for (int i = 0; i < j->n; ++i) {
        long long b = stat(j->path[i], &st) == 0 ? (long long)st.st_size : 0;
        if (unlink(j->path[i]) != 0) continue;
        ++j->gone;
        snprintf(t, sizeof(t), "%s.thumb", j->path[i]);
        if (stat(t, &st) == 0 && unlink(t) == 0) b += (long long)st.st_size;
        snprintf(t, sizeof(t), "%s.ach", j->path[i]);   /* what the achievements had counted */
        unlink(t);
        j->freed += b;
    }
}

static void run(void *p) {
    job_t *j = p;
    if (j->kind == JOB_DELETE) job_delete(j);
    job_read(j);   /* after a delete the list is read again: it always says what is on the card */
}

static job1_t W = {.name = "saves-scan", .stack = 1 << 20, .size = sizeof(job_t), .run = run, .drop = drop};

/* ---- main thread ---- */

static uint32_t h32(const char *s, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ (unsigned char)s[i]) * 16777619u;
    return h;
}

static size_t rom_stem(const game_rom_t *rom, const char **s) {   /* as retroarch_rom_stem() */
    const char *sl = strrchr(rom->path, '/');
    *s = sl ? sl + 1 : rom->path;
    const char *dot = strrchr(*s, '.');
    size_t n = dot && dot != *s ? (size_t)(dot - *s) : strlen(*s);
    return n > 159 ? 159 : n;
}

/* Which game each entry is: its title, its cover, when it was played. */
static void name_all(save_set_t *s) {
    uint32_t *h = NULL;
    int hc = -1, hn = 0;
    games_lib_ensure();
    g_gen = games_lib_gen();
    for (int i = 0; i < s->n; ++i) {   /* a system's games stand together: one hash table each */
        save_game_t *g = &s->v[i];
        g->rom = NULL;
        g->con = g->folder[0] ? games_sys_find(g->folder) : -1;
        games_lib_title(g->stem, g->title, sizeof(g->title));
        if (!g->title[0]) snprintf(g->title, sizeof(g->title), "%.95s", g->stem);
        if (g->con < 0) continue;
        const game_rom_t *all = games_lib_roms(g->con, &hn);
        const char *st;
        if (hc != g->con) {
            uint32_t *w = realloc(h, (size_t)(hn ? hn : 1) * sizeof(*w));
            if (!w) break;
            h = w; hc = g->con;
            for (int k = 0; k < hn; ++k) { size_t n = rom_stem(&all[k], &st); h[k] = h32(st, n); }
        }
        size_t want = strlen(g->stem);
        uint32_t key = h32(g->stem, want);
        for (int k = 0; k < hn && !g->rom; ++k)
            if (h[k] == key && rom_stem(&all[k], &st) == want && !memcmp(st, g->stem, want)) g->rom = &all[k];
        if (!g->rom) continue;
        snprintf(g->title, sizeof(g->title), "%s", g->rom->title);
        time_t p = games_played_at(g->rom->path);
        if (p > g->last) g->last = p;
    }
    free(h);
}

static int by_size(const void *a, const void *b) {
    const save_game_t *x = a, *y = b;
    return x->bytes != y->bytes ? (x->bytes < y->bytes ? 1 : -1) : strcmp(x->title, y->title);
}
static int by_last(const void *a, const void *b) {
    const save_game_t *x = a, *y = b;
    return x->last != y->last ? (x->last < y->last ? 1 : -1) : by_size(a, b);
}
void saves_sort(int last) {
    g_by_last = last;
    if (g_set.n > 1) qsort(g_set.v, (size_t)g_set.n, sizeof(*g_set.v), last ? by_last : by_size);
}

static int by_folder(const void *a, const void *b) { return strcmp(((const save_game_t *)a)->folder, ((const save_game_t *)b)->folder); }

int saves_relink(void) {
    if (g_set.n <= 0 || g_gen == games_lib_gen()) return 0;
    qsort(g_set.v, (size_t)g_set.n, sizeof(*g_set.v), by_folder);
    name_all(&g_set);
    saves_sort(g_by_last);
    return 1;
}

const save_set_t *saves_set(void) { return &g_set; }
int  saves_ready(void) { return g_ready; }
int  saves_busy(void) { return g_again || job1_inflight(&W, NULL); }

void saves_read(void) {
    job_t j = {.kind = JOB_READ};
    snprintf(j.root, sizeof(j.root), "%.400s", retroarch_files_base());
    g_again = job1_submit(&W, &j) != 0;   /* still at work: once more when it is done */
}

int saves_poll(int *gone, long long *freed) {
    job_t j;
    *gone = -1; *freed = 0;
    if (!job1_take(&W, &j)) return 0;
    if (j.kind == JOB_DELETE) { *gone = j.gone; *freed = j.freed; }
    set_free(&g_set);
    g_set = j.set;
    memset(&j.set, 0, sizeof(j.set));
    drop(&j);
    name_all(&g_set);
    saves_sort(g_by_last);
    g_ready = 1;
    if (g_again) saves_read();
    return 1;
}

void saves_path(const save_game_t *g, int slot, char *out, size_t cap) {
    char num[24];
    const char *e = slot == GST_AUTO ? ".auto" : slot == GST_RESET ? ".reset" : slot == GST_CHEATS ? ".cheats" : slot == GST_FRESH ? ".fresh" : num;
    snprintf(num, sizeof(num), "%d", slot >= GST_QUICK ? slot - GST_QUICK : slot);
    snprintf(out, cap, "%.400s/states/%.100s%s%.300s.state%s", retroarch_files_base(), g->folder, g->folder[0] ? "/" : "", g->stem, e);
}

int saves_delete(const save_game_t *g, const int *slots, int n) {
    if (n <= 0 || saves_busy() || (dev_snapshot_active() && !getenv("POCKETOS_SNAPSHOT_STATES"))) return -1;
    job_t j = {.kind = JOB_DELETE};
    snprintf(j.root, sizeof(j.root), "%.400s", retroarch_files_base());
    j.path = calloc((size_t)n, sizeof(*j.path));
    if (!j.path) return -1;
    char p[900];
    for (int i = 0; i < n; ++i) {
        saves_path(g, slots[i], p, sizeof(p));
        if ((j.path[j.n] = strdup(p)) != NULL) ++j.n;
    }
    if (job1_submit(&W, &j) == 0) return 0;
    drop(&j);
    return -1;
}

void saves_forget(void) { set_free(&g_set); g_ready = 0; }
