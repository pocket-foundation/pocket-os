/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_port_meta.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#define PM_MAX 256
typedef struct { char sh[96]; signed char rt; time_t when; } pmeta_t;
static pmeta_t g_meta[PM_MAX];
static int     g_n;
static char    g_dir[512];
static int     g_valid;

/* port.json "runtime" -> label (PortMaster runtime squashfs names: love_11.5,
 * frt_3.5.2 (godot), mono-6.12..., gmloader...). */
static const struct { const char *key, *label; } RT[] = {
    {"love", "l\xC3\xB6ve"}, {"frt", "godot"}, {"godot", "godot"}, {"mono", "mono"}, {"gmloader", "gamemaker"},
    {"gamemaker", "gamemaker"}, {"solarus", "solarus"}, {"pyxel", "pyxel"}, {"java", "java"}, {"weston", "weston"},
};
#define NRT ((int)(sizeof(RT) / sizeof(RT[0])))
#define RT_NATIVE NRT   /* a native binary in the port's folder */

void games_port_meta_invalidate(void) { g_valid = 0; }

static int runtime_of(const char *json) {
    const char *k = strstr(json, "\"runtime\"");
    if (!k) return -1;
    k += 9;
    while (*k == ' ' || *k == ':' || *k == '\t' || *k == '\n' || *k == '[') ++k;
    if (*k != '"') return -1;   /* null: no runtime needed, or not said */
    char v[64];
    int i = 0;
    for (++k; *k && *k != '"' && i < 63; ++k) v[i++] = (char)tolower((unsigned char)*k);
    v[i] = '\0';
    for (int r = 0; r < NRT; ++r) if (strstr(v, RT[r].key)) return r;
    return -1;
}

/* Every "<name>.sh" string inside the "items" array gets this folder's facts. */
static void add_items(const char *json, int rt, time_t when) {
    const char *a = strstr(json, "\"items\"");
    const char *e = a ? strchr(a, ']') : NULL;
    for (const char *q = a ? strchr(a, '[') : NULL; q && e && q < e && g_n < PM_MAX;) {
        const char *s = strchr(q, '"');
        if (!s || s > e) break;
        const char *t = strchr(s + 1, '"');
        if (!t || t > e) break;
        size_t len = (size_t)(t - s - 1);
        if (len > 3 && len < sizeof(g_meta[0].sh) && !strncmp(t - 3, ".sh", 3)) {
            snprintf(g_meta[g_n].sh, sizeof(g_meta[0].sh), "%.*s", (int)len, s + 1);
            g_meta[g_n].rt = (signed char)rt; g_meta[g_n].when = when; ++g_n;
        }
        q = t + 1;
    }
}

/* No runtime in port.json: what the folder holds says it (a .love game, a godot
 * .pck, a native aarch64 binary, a GameMaker apk); else unknown (-2 = native). */
static int runtime_from_files(const char *pdir) {
    DIR *d = opendir(pdir);
    if (!d) return -1;
    int rt = -1;
    struct dirent *de;
    while (rt < 0 && (de = readdir(d)) != NULL) {
        const char *dot = strrchr(de->d_name, '.');
        if (!dot) continue;
        if (!strcasecmp(dot, ".love")) rt = 0;
        else if (!strcasecmp(dot, ".pck")) rt = 1;
        else if (!strcasecmp(dot, ".apk")) rt = 4;
        else if (!strcasecmp(dot, ".aarch64")) rt = RT_NATIVE;
    }
    closedir(d);
    return rt;
}

static void build(const char *dir) {
    g_n = 0; g_valid = 1;
    snprintf(g_dir, sizeof(g_dir), "%s", dir);
    DIR *d = opendir(dir);
    if (!d) return;
    static char buf[16384];
    struct dirent *de;
    while ((de = readdir(d)) != NULL && g_n < PM_MAX) {
        if (de->d_name[0] == '.' || !strcmp(de->d_name, "PortMaster")) continue;
        char pdir[768], pj[800];
        struct stat st;
        snprintf(pdir, sizeof(pdir), "%s/%s", dir, de->d_name);
        snprintf(pj, sizeof(pj), "%s/port.json", pdir);
        if (stat(pdir, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        FILE *f = fopen(pj, "r");
        if (!f) continue;
        size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        buf[n] = '\0';
        int rt = runtime_of(buf);
        add_items(buf, rt >= 0 ? rt : runtime_from_files(pdir), st.st_mtime);
    }
    closedir(d);
}

static const pmeta_t *find(const char *sh_path) {
    const char *sl = sh_path ? strrchr(sh_path, '/') : NULL;
    if (!sl) return NULL;
    char dir[512];
    snprintf(dir, sizeof(dir), "%.*s", (int)(sl - sh_path), sh_path);
    if (!g_valid || strcmp(dir, g_dir) != 0) build(dir);
    for (int i = 0; i < g_n; ++i) if (!strcmp(g_meta[i].sh, sl + 1)) return &g_meta[i];
    return NULL;
}

const char *games_port_runtime(const char *sh_path) {
    const pmeta_t *m = find(sh_path);
    if (!m || m->rt < 0) return NULL;
    return m->rt == RT_NATIVE ? "native" : RT[(int)m->rt].label;
}

int games_port_is_new(const char *sh_path) {
    const pmeta_t *m = find(sh_path);
    time_t now = time(NULL);
    return m && now > 1577836800 && m->when > 1577836800 && now - m->when < 7 * 86400 && now >= m->when;
}
