/* SPDX-License-Identifier: AGPL-3.0-only */
/* Marks shared with the web companion, and finished games (games_marks.h). */
#define _DEFAULT_SOURCE   /* flock */
#ifndef __APPLE__
#define _POSIX_C_SOURCE 200809L
#endif
#include "domains/games/games_marks.h"
#include "domains/games/games_fav.h"
#include "domains/games/games_time.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/fsx.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static game_done_t *g_d;
static int          g_n, g_cap, g_loaded;
static unsigned     g_rev = 1;
static struct stat  g_was[2];
static const char *const FILES[2] = {"favorites.tsv", "finished.tsv"};

unsigned games_marks_rev(void) { return g_rev; }

void games_marks_path(const char *file, char *out, size_t cap, int mk) {
    const char *root = getenv("POCKET_FILES_ROOT");
    char d[512];
    snprintf(d, sizeof(d), "%.480s/.pocketos", root && root[0] ? root : "/mnt/SD1");
    if (mk) mkdir(d, 0755);
    snprintf(out, cap, "%s/%s", d, file);
}

/* -1 = the other side holds it for longer than a write takes. */
static int lock(void) {
    char p[560];
    games_marks_path("marks.lock", p, sizeof(p), 1);
    int fd = open(p, O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    for (int i = 0; fd >= 0 && i < 40; ++i) {
        if (flock(fd, LOCK_EX | LOCK_NB) == 0) return fd;
        if (errno != EWOULDBLOCK && errno != EINTR) break;
        SDL_Delay(10);
    }
    if (fd >= 0) close(fd);
    return -1;
}

static int is_line(const char *line, const char *folder, const char *rel) {
    size_t a = strlen(folder), b = strlen(rel);
    return !strncmp(line, folder, a) && line[a] == '\t' && !strncmp(line + a + 1, rel, b) && line[a + 1 + b] == '\t';
}

int games_marks_edit(const char *file, const char *folder, const char *rel, const char *value) {
    if (dev_snapshot_active() && !getenv("POCKETOS_SNAPSHOT_STATES")) return 0;   /* snapshots write nothing */
    if (!folder[0] || !rel[0] || strpbrk(rel, "\t\r\n")) return -1;
    int fd = lock(), rc = -1;
    if (fd < 0) return -1;
    char p[560], *line = NULL;
    size_t cap = 0;
    games_marks_path(file, p, sizeof(p), 0);
    FILE *in = fopen(p, "r");
    fsx_out_t o;
    FILE *f = in || errno == ENOENT ? fsx_begin(&o, p) : NULL;   /* a file that can't be read is not replaced */
    if (f) {
        while (in && getline(&line, &cap, in) > 0) {
            line[strcspn(line, "\r\n")] = '\0';
            if (line[0] && !is_line(line, folder, rel)) fprintf(f, "%s\n", line);
        }
        if (value) fprintf(f, "%s\t%s\t%s\n", folder, rel, value);
        if (in && ferror(in)) { fclose(o.f); unlink(o.tmp); }
        else rc = fsx_commit(&o, 1);
    }
    if (in) fclose(in);
    free(line);
    close(fd);   /* unlocks */
    return rc;
}

/* ---- finished ---- */

static void load(void) {
    char p[560], *line = NULL;
    size_t cap = 0;
    while (g_n > 0) free((char *)g_d[--g_n].folder);
    g_loaded = 1;
    ++g_rev;
    games_marks_path(FILES[1], p, sizeof(p), 0);
    FILE *f = fopen(p, "r");
    while (f && getline(&line, &cap, f) > 0) {
        char *c[4] = {line};
        int n = 1;
        line[strcspn(line, "\r\n")] = '\0';
        for (char *q = line; n < 4 && (q = strchr(q, '\t')); ) { *q++ = '\0'; c[n++] = q; }
        if (n < 3 || !c[0][0] || !c[1][0]) continue;
        if (g_n == g_cap) {
            game_done_t *v = realloc(g_d, (size_t)(g_cap ? g_cap * 2 : 32) * sizeof(*v));
            if (!v) break;
            g_d = v; g_cap = g_cap ? g_cap * 2 : 32;
        }
        size_t a = strlen(c[0]) + 1, b = strlen(c[1]) + 1;
        char *m = malloc(a + b);
        if (!m) break;
        memcpy(m, c[0], a);
        memcpy(m + a, c[1], b);
        g_d[g_n++] = (game_done_t){m, m + a, atoll(c[2]), n > 3 ? atoll(c[3]) : 0};
    }
    if (f) fclose(f);
    free(line);
}

const game_done_t *games_done_of(const char *folder, const char *rel) {
    if (!g_loaded) load();
    for (int i = 0; i < g_n; ++i) if (!strcmp(g_d[i].rel, rel) && !strcmp(g_d[i].folder, folder)) return &g_d[i];
    return NULL;
}

int games_done_count(void) { if (!g_loaded) load(); return g_n; }
const game_done_t *games_done_at(int i) { return &g_d[i]; }

static void look(int i, struct stat *st) {
    char p[560];
    games_marks_path(FILES[i], p, sizeof(p), 0);
    if (stat(p, st) != 0) memset(st, 0, sizeof(*st));
}

static void flag(void) {   /* the library's own copy: walls ask per picture */
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        int n = 0;
        const game_rom_t *r = games_lib_roms(c, &n);
        for (int i = 0; i < n; ++i) {
            const char *rel = g_n ? games_lib_rel(&r[i]) : NULL;
            int on = rel && games_done_of(games_lib_console(c)->folder, rel) != NULL;
            if (r[i].finished != on) games_lib_set_done(c, i, on);
        }
    }
}

void games_done_apply(void) {
    for (int i = 0; i < 2; ++i) look(i, &g_was[i]);   /* before reading: a change in between is news */
    load();
    flag();
}

int games_done_set(const char *folder, const char *rel, int on) {
    char v[64];
    game_time_t t = {0, 0, 0, 0};
    games_time_get(folder, rel, &t);
    snprintf(v, sizeof(v), "%lld\t%lld", clock_valid() ? (long long)clock_now() : 0, t.secs);
    if (games_marks_edit(FILES[1], folder, rel, on ? v : NULL) != 0) return -1;
    games_done_apply();
    return 0;
}

int games_done_path(const char *path, long long played) {
    if (!g_loaded) load();
    size_t pl = strlen(path);
    for (int i = 0; i < g_n; ++i) {
        size_t rl = strlen(g_d[i].rel);
        if (pl < rl + 3 || strcmp(path + pl - rl, g_d[i].rel) != 0 || path[pl - rl - 1] != '/') continue;
        char dir[64];
        size_t e = pl - rl - 1, s = e;
        while (s > 0 && path[s - 1] != '/') --s;
        snprintf(dir, sizeof(dir), "%.*s", (int)(e - s), path + s);
        int con = games_sys_find(dir);
        if (con >= 0 && !strcmp(games_lib_console(con)->folder, g_d[i].folder)) return !g_d[i].when || played <= g_d[i].when;
    }
    return 0;
}

void games_forget_apply(void) {
    char p[560], line[1200];
    games_marks_path("forget.tsv", p, sizeof(p), 0);
    if (dev_snapshot_active() || access(p, F_OK) != 0 || !games_time_ready()) return;
    int fd = lock();
    FILE *f = fd >= 0 ? fopen(p, "r") : NULL;
    while (f && fgets(line, sizeof(line), f)) {
        char *rel = strchr(line, '\t');
        if (!rel) continue;
        *rel++ = '\0';
        rel[strcspn(rel, "\t\r\n")] = '\0';
        games_time_forget(line, rel);
    }
    if (f) { fclose(f); unlink(p); }
    if (fd >= 0) close(fd);   /* unlocks */
}

int games_marks_poll(void) {
    int news = 0;
    games_forget_apply();
    for (int i = 0; i < 2; ++i) {
        struct stat st;
        look(i, &st);
        news |= st.st_mtime != g_was[i].st_mtime || st.st_size != g_was[i].st_size || st.st_ino != g_was[i].st_ino;
    }
    if (!news) return 0;
    games_done_apply();
    games_fav_apply();
    return 1;
}
