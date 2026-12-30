/* SPDX-License-Identifier: AGPL-3.0-only */
/* PortMaster art (games_cover_port.h): each port keeps its pictures in its own folder, named in <ports>/<dir>/port.json
 * ("items" lists "<Name>.sh", attr.image.cover / screenshot). One pass over the port.json files the first time a port of
 * that folder is asked for (no scan at startup), then from memory until the next rescan. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_cover_port.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAX_DIRS 4   /* ports folders: one per card */
typedef struct { char sh[128], dir[160], cover[96], shot[96]; } port_t;   /* cover, shot: file names, "" = none */
static struct { char path[512]; port_t *p; int n, cap; } g_dir[MAX_DIRS];
static int g_ndirs;

void games_cover_port_flush(void) {
    for (int i = 0; i < g_ndirs; ++i) free(g_dir[i].p);
    memset(g_dir, 0, sizeof(g_dir));
    g_ndirs = 0;
}

static int readable(const char *dir, const char *name) {
    struct stat st;
    char p[900];
    return snprintf(p, sizeof(p), "%s/%s", dir, name) < (int)sizeof(p) && stat(p, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 &&
           st.st_size <= 8 * 1024 * 1024;
}

/* The picture called `key`: the name in port.json's image object, else the plain file name. */
static void picture(const char *dir, const char *json, const char *key, char *out, size_t cap) {
    char pat[32];
    const char *img = strstr(json, "\"image\""), *end = img ? strchr(img, '}') : NULL;
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *k = img ? strstr(img, pat) : NULL;
    if (k && end && k < end) {
        k += strlen(pat);
        k += strspn(k, " \t\r\n:");
        size_t n = *k == '"' ? strcspn(k + 1, "\"\\\n") : 0;   /* null: there is none */
        if (n > 0 && n < cap && k[n + 1] == '"') {
            snprintf(out, cap, "%.*s", (int)n, k + 1);
            if (!strchr(out, '/') && readable(dir, out)) return;   /* a file in the port's folder */
        }
    }
    static const char *const ex[] = {"png", "jpg", "jpeg"};
    for (int i = 0; i < 3; ++i) {
        snprintf(out, cap, "%s.%s", key, ex[i]);
        if (readable(dir, out)) return;
    }
    out[0] = '\0';
}

/* Every "<Name>.sh" the file names belongs to the port in this folder. */
static void add(int d, const char *name, const char *full, const char *json) {
    port_t t = {"", "", "", ""};
    if (strlen(name) >= sizeof(t.dir)) return;
    snprintf(t.dir, sizeof(t.dir), "%s", name);
    int looked = 0;
    for (const char *q = strchr(json, '"'), *e; q && (e = strchr(q + 1, '"')) != NULL; q = strchr(e + 1, '"')) {
        size_t n = (size_t)(e - q - 1);
        if (n < 4 || n >= sizeof(t.sh) || strncmp(e - 3, ".sh", 3) != 0) continue;
        if (!looked) { picture(full, json, "cover", t.cover, sizeof(t.cover)); picture(full, json, "screenshot", t.shot, sizeof(t.shot)); looked = 1; }
        snprintf(t.sh, sizeof(t.sh), "%.*s", (int)n, q + 1);
        if (g_dir[d].n == g_dir[d].cap) {
            int cap = g_dir[d].cap ? g_dir[d].cap * 2 : 32;
            port_t *p = realloc(g_dir[d].p, (size_t)cap * sizeof(*p));
            if (!p) return;
            g_dir[d].p = p; g_dir[d].cap = cap;
        }
        g_dir[d].p[g_dir[d].n++] = t;
    }
}

static int open_dir(const char *ports) {
    for (int i = 0; i < g_ndirs; ++i) if (!strcmp(g_dir[i].path, ports)) return i;
    if (g_ndirs == MAX_DIRS) games_cover_port_flush();
    int k = g_ndirs++;
    snprintf(g_dir[k].path, sizeof(g_dir[k].path), "%s", ports);
    DIR *d = opendir(ports);
    if (!d) return k;
    static char buf[16384];
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || strcmp(e->d_name, "PortMaster") == 0) continue;
        char full[768], pj[800];
        snprintf(full, sizeof(full), "%s/%s", ports, e->d_name);
        snprintf(pj, sizeof(pj), "%s/port.json", full);
        FILE *f = fopen(pj, "r");
        if (!f) continue;
        size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        buf[n] = '\0';
        add(k, e->d_name, full, buf);
    }
    closedir(d);
    return k;
}

static const port_t *find(const char *sh_path, int *dir) {
    const char *slash = sh_path ? strrchr(sh_path, '/') : NULL;
    char ports[512];
    if (!slash || slash - sh_path >= (long)sizeof(ports)) return NULL;
    snprintf(ports, sizeof(ports), "%.*s", (int)(slash - sh_path), sh_path);
    *dir = open_dir(ports);
    for (int i = 0; i < g_dir[*dir].n; ++i) if (!strcmp(g_dir[*dir].p[i].sh, slash + 1)) return &g_dir[*dir].p[i];
    return NULL;
}

int games_cover_port(const char *sh_path, char *out, size_t cap) {
    int d;
    const port_t *p = find(sh_path, &d);
    if (!p || (!p->cover[0] && !p->shot[0])) return 0;
    int two = p->cover[0] && p->shot[0];
    return snprintf(out, cap, "%s/%s/%s%s%s", g_dir[d].path, p->dir, p->cover[0] ? p->cover : p->shot, two ? "\n" : "", two ? p->shot : "") < (int)cap;
}

int games_cover_port_shot(const char *sh_path, char *out, size_t cap) {
    int d;
    const port_t *p = find(sh_path, &d);
    return p && p->shot[0] && snprintf(out, cap, "%s/%s/%s", g_dir[d].path, p->dir, p->shot) < (int)cap;
}
