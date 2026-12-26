/* SPDX-License-Identifier: AGPL-3.0-only */
#define _XOPEN_SOURCE 700   /* realpath */
#include "domains/games/games_m3u.h"
#include "core/disc_refs.h"

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define M3U_MAX 32   /* discs per playlist */

static char g_copy[PATH_MAX], g_dir[PATH_MAX];

typedef struct { char path[M3U_MAX][1024]; int n; } list_t;

static void collect(const char *abs_path, void *ud) {
    list_t *l = ud;
    if (l->n < M3U_MAX) snprintf(l->path[l->n++], sizeof(l->path[0]), "%s", abs_path);
}

/* The real spelling of a file whose name differs only in case (ext4 test cards;
 * exFAT does not care). 1 = path rewritten. */
static int fix_case(char *path, size_t cap) {
    if (access(path, R_OK) == 0) return 0;
    char *sl = strrchr(path, '/');
    if (!sl) return 0;
    *sl = '\0';
    DIR *d = opendir(path[0] ? path : "/");
    int hit = 0;
    if (d) {
        struct dirent *de;
        while (!hit && (de = readdir(d)) != NULL)
            if (!strcasecmp(de->d_name, sl + 1) && strlen(path) + strlen(de->d_name) + 2 <= cap) {
                memmove(sl + 1, de->d_name, strlen(de->d_name) + 1);
                hit = 1;
            }
        closedir(d);
    }
    *sl = '/';
    return hit;
}

/* 1 when a core would read the raw file differently from our parse. */
static int needs_copy(const char *rom_path, list_t *l) {
    FILE *f = fopen(rom_path, "rb");
    if (!f) return 0;
    int need = 0, at0 = 1;
    char line[1100];
    while (!need && fgets(line, sizeof(line), f)) {
        if (at0 && (unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF) need = 1;
        at0 = 0;
        line[strcspn(line, "\r\n")] = '\0';
        if (!line[0] || line[0] == '#') continue;
        size_t n = strlen(line);
        if (strchr(line, '\\') || strchr(line, '|') || line[0] == '/' || line[0] == ' ' || line[0] == '\t'
            || line[n - 1] == ' ' || line[n - 1] == '\t') need = 1;
    }
    fclose(f);
    for (int i = 0; i < l->n; ++i) need |= fix_case(l->path[i], sizeof(l->path[i]));
    return need;
}

void games_m3u_cleanup(void) {
    if (g_copy[0]) unlink(g_copy);
    if (g_dir[0]) rmdir(g_dir);
    g_copy[0] = g_dir[0] = '\0';
}

int games_m3u_prepare(const char *rom_path, char *out, size_t cap) {
    const char *dot = rom_path ? strrchr(rom_path, '.') : NULL;
    if (!dot || strcasecmp(dot, ".m3u") != 0) return 0;
    static list_t l;   /* 32 KB: off the stack */
    l.n = 0;
    if (disc_m3u_each(rom_path, collect, &l) <= 0 || !needs_copy(rom_path, &l)) return 0;
    games_m3u_cleanup();
    const char *tmp = getenv("POCKETOS_ROM_CACHE");
    char root[PATH_MAX];
    snprintf(root, sizeof(root), "%s", tmp && tmp[0] ? tmp : "/tmp/pocketos/rom-cache");
    mkdir("/tmp/pocketos", 0755); mkdir(root, 0755);
    snprintf(g_dir, sizeof(g_dir), "%.4000s/m3u", root);
    mkdir(g_dir, 0700);
    char real[PATH_MAX];
    if (!realpath(g_dir, real)) { g_dir[0] = '\0'; return 0; }
    int depth = 0;   /* "../" per folder takes the copy's folder back to "/" */
    for (const char *c = real; *c; ++c) depth += *c == '/' && c[1];
    const char *sl = strrchr(rom_path, '/');
    snprintf(g_copy, sizeof(g_copy), "%.3000s/%.250s", g_dir, sl ? sl + 1 : rom_path);
    FILE *f = fopen(g_copy, "w");
    if (!f) { games_m3u_cleanup(); return 0; }
    for (int i = 0; i < l.n; ++i) {
        for (int k = 0; k < depth; ++k) fputs("../", f);
        fprintf(f, "%s\n", l.path[i] + 1);
    }
    if (fclose(f) != 0) { games_m3u_cleanup(); return 0; }
    snprintf(out, cap, "%s", g_copy);
    return 1;
}
