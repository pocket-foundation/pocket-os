/* SPDX-License-Identifier: AGPL-3.0-only */
#define _XOPEN_SOURCE 700   /* realpath (glibc hides it under plain _POSIX_C_SOURCE) */
#include "domains/games/games_library.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_fav.h"
#include "domains/games/games_time.h"
#include "domains/games/games_index.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_rules.h"
#include "core/home_data.h"
#include "core/prefs.h"

#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_ROOTS   8
#define MAX_DEPTH   3      /* subfolder levels below a system folder */
#define MAX_SYSDIRS 64

static game_rom_t *g_roms[GAMES_CON_COUNT];
static int         g_cnt[GAMES_CON_COUNT];
static int         g_cap[GAMES_CON_COUNT];
static int         g_favs[GAMES_CON_COUNT];   /* favorites per system */
static int         g_total, g_scanned;
static char        g_roots[MAX_ROOTS][PATH_MAX];
static int         g_nroots;
static char        g_seen[MAX_SYSDIRS][PATH_MAX];
static int         g_nseen;

/* ES-DE media/meta folders (and our own bookkeeping dirs) are never ROM content. */
static int skip_dir(const char *name) {
    static const char *const skip[] = {"images", "videos", "manuals", "media", "downloaded_media", "gamelists",
        "covers", "screenshots", "marquees", "miximages", "3dboxes", "titlescreens", "snaps", "saves", "states", "bios"};
    if (name[0] == '.') return 1;
    for (size_t i = 0; i < sizeof(skip) / sizeof(skip[0]); ++i)
        if (strcasecmp(name, skip[i]) == 0) return 1;
    return 0;
}

static int match_ext(const char *name, const char *exts, char *ext_out, size_t ecap) {
    const char *dot = strrchr(name, '.');
    if (!dot || !dot[1]) return 0;
    for (const char *p = exts; *p;) {
        const char *bar = strchr(p, '|');
        size_t len = bar ? (size_t)(bar - p) : strlen(p);
        if (strlen(dot) == len && strncasecmp(dot, p, len) == 0) {
            size_t j = 0;
            for (const char *s = dot + 1; *s && j + 1 < ecap; ++s) ext_out[j++] = (char)toupper((unsigned char)*s);
            ext_out[j] = '\0';
            return 1;
        }
        if (!bar) break;
        p = bar + 1;
    }
    return 0;
}

/* Display title from a file name: no extension, no "(...)" / "[...]" tags, no leading "NNNN - ". */
static void clean_title(const char *filename, char *out, size_t cap) {
    char stem[256], t[256];
    snprintf(stem, sizeof(stem), "%s", filename);
    char *dot = strrchr(stem, '.');
    if (dot && dot != stem) *dot = '\0';
    if ((dot = strrchr(stem, '.')) && dot != stem && !strcasecmp(dot, ".p8")) *dot = '\0';   /* "game.p8.png" */
    size_t o = 0;
    int depth = 0;
    char open = 0;
    for (const char *p = stem; *p && o + 1 < sizeof(t); ++p) {
        char c = *p == '_' ? ' ' : *p;
        if (depth == 0 && (c == '(' || c == '[')) { depth = 1; open = c; continue; }
        if (depth > 0) {
            if (c == (open == '(' ? ')' : ']')) depth = 0;
            continue;
        }
        if (c == ' ' && (o == 0 || t[o - 1] == ' ')) continue;
        t[o++] = c;
    }
    while (o > 0 && t[o - 1] == ' ') --o;
    t[o] = '\0';
    const char *s = t;
    size_t d = 0;
    while (isdigit((unsigned char)s[d])) ++d;
    if (d >= 1 && d <= 5 && strncmp(s + d, " - ", 3) == 0 && s[d + 3]) s += d + 3;
    if (!*s) { snprintf(t, sizeof(t), "%s", stem); s = t; }   /* all tags: keep the raw stem */
    snprintf(out, cap, "%.*s", (int)cap - 1, s);
}

static void fmt_size(off_t sz, char *out, size_t cap) {
    if (sz >= 1024 * 1024) snprintf(out, cap, "%.1f MB", (double)sz / (1024.0 * 1024.0));
    else if (sz >= 1024)   snprintf(out, cap, "%ld KB", (long)(sz / 1024));
    else                   snprintf(out, cap, "%d B", (int)sz);
}

static game_rom_t *rom_slot(int con) {
    if (g_total >= GAMES_MAX_TOTAL || g_cnt[con] >= GAMES_MAX_ROMS) return NULL;
    if (g_cnt[con] == g_cap[con]) {
        int nc = g_cap[con] ? g_cap[con] * 2 : 64;
        if (nc > GAMES_MAX_ROMS) nc = GAMES_MAX_ROMS;
        game_rom_t *n = realloc(g_roms[con], (size_t)nc * sizeof(game_rom_t));
        if (!n) return NULL;
        g_roms[con] = n; g_cap[con] = nc;
    }
    game_rom_t *r = &g_roms[con][g_cnt[con]++];
    memset(r, 0, sizeof(*r));
    ++g_total;
    return r;
}

/* The Neo Geo BIOS lies beside the games because the core looks for it there; it is not a game (user decision 2026-12-26). */
static int is_bios_set(const char *name) { return !strcasecmp(name, "neogeo.zip") || !strcasecmp(name, "neogeo.7z"); }

static void walk(int con, const char *dir, int depth, int root) {
    DIR *d = opendir(dir);
    if (!d) return;
    const game_console_t *sys = games_lib_console(con);
    int maxd = sys->launch == GAME_LAUNCH_PORT ? 0 : MAX_DEPTH;   /* ports: top-level scripts only */
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char full[512];
        if (snprintf(full, sizeof(full), "%s/%s", dir, de->d_name) >= (int)sizeof(full)) continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < maxd && !skip_dir(de->d_name) && !prefs_hide_entry(dir, de->d_name, 1))
                walk(con, full, depth + 1, root);
            continue;
        }
        char ext[8];
        if (!S_ISREG(st.st_mode) || is_bios_set(de->d_name) || !match_ext(de->d_name, sys->exts, ext, sizeof(ext))) continue;
        if (strlen(full) >= sizeof(((game_rom_t *)0)->path)) continue;
        int cart = !strcmp(ext, "PNG");   /* PICO-8: the picture is the game */
        if (cart && !games_pico8_cart(full)) continue;
        game_rom_t *r = rom_slot(con);
        if (!r) break;
        clean_title(de->d_name, r->title, sizeof(r->title));
        snprintf(r->path, sizeof(r->path), "%.383s", full);
        snprintf(r->ext, sizeof(r->ext), "%s", cart ? "P8" : ext);
        if (cart) r->image = strdup(full);
        fmt_size(st.st_size, r->size_str, sizeof(r->size_str));
        r->con = (unsigned short)con;
        r->root = (unsigned short)root;
    }
    closedir(d);
    /* Ports: PortMaster itself sits on the shelf with the games it installed. */
    if (sys->launch == GAME_LAUNCH_PORT && depth == 0) {
        char pm[512];
        struct stat st;
        if (snprintf(pm, sizeof(pm), "%s/PortMaster/PortMaster.sh", dir) < (int)sizeof(pm) && stat(pm, &st) == 0) {
            game_rom_t *r = rom_slot(con);
            if (r) {
                snprintf(r->title, sizeof(r->title), "PortMaster");
                snprintf(r->path, sizeof(r->path), "%.383s", pm);
                snprintf(r->ext, sizeof(r->ext), "sh");
                fmt_size(st.st_size, r->size_str, sizeof(r->size_str));
                r->con = (unsigned short)con;
                r->root = (unsigned short)root;
            }
        }
    }
}

static void free_rom(game_rom_t *r) { free(r->image); r->image = NULL; free(r->genre); r->genre = NULL; free(r->maker); r->maker = NULL; }

static void scan_system(int con, const char *dir, int root) {
    char real[PATH_MAX];
    if (!realpath(dir, real)) return;
    for (int i = 0; i < g_nseen; ++i) if (strcmp(g_seen[i], real) == 0) return;   /* alias spelled twice */
    if (g_nseen < MAX_SYSDIRS) snprintf(g_seen[g_nseen++], PATH_MAX, "%s", real);
    int first = g_cnt[con];
    walk(con, dir, 0, root);
    int n = g_cnt[con] - first;
    if (n <= 0) return;
    unsigned char *hide = calloc((size_t)n, 1);
    if (!hide) return;
    games_rules_apply(&g_roms[con][first], n, hide, dir, g_roots[root], games_lib_console(con)->folder);
    int w = first;
    for (int i = 0; i < n; ++i) {
        game_rom_t *src = &g_roms[con][first + i];
        if (hide[i]) { free_rom(src); --g_total; continue; }
        if (w != first + i) g_roms[con][w] = *src;
        ++w;
    }
    g_cnt[con] = w;
    free(hide);
}

static void scan_root(const char *root) {
    char real[PATH_MAX];
    if (!root || !root[0] || !realpath(root, real) || g_nroots >= MAX_ROOTS) return;
    for (int i = 0; i < g_nroots; ++i) if (strcmp(g_roots[i], real) == 0) return;
    int ri = g_nroots++;
    snprintf(g_roots[ri], PATH_MAX, "%s", real);
    DIR *d = opendir(real);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.' || skip_dir(de->d_name)) continue;
        int con = games_sys_find(de->d_name);
        if (con < 0) continue;
        char dir[PATH_MAX + 300];
        snprintf(dir, sizeof(dir), "%s/%s", real, de->d_name);
        struct stat st;
        if (stat(dir, &st) == 0 && S_ISDIR(st.st_mode) && !prefs_hide_entry(real, de->d_name, 1))
            scan_system(con, dir, ri);
    }
    closedir(d);
}

/* PortMaster sits first on the ports shelf (user decision 2026-12-13: reach it without searching). */
int games_is_portmaster(const char *path) {
    size_t n = strlen(path), k = strlen("/PortMaster/PortMaster.sh");
    return n >= k && strcmp(path + n - k, "/PortMaster/PortMaster.sh") == 0;
}

static int cmp_rom(const void *a, const void *b) {
    const game_rom_t *x = a, *y = b;
    if (games_is_portmaster(x->path) != games_is_portmaster(y->path)) return games_is_portmaster(x->path) ? -1 : 1;
    int c = strcasecmp(x->title, y->title);
    return c ? c : strcmp(x->path, y->path);
}

static unsigned g_gen;
unsigned games_lib_gen(void) { return g_gen; }

void games_lib_rescan(void) {
    ++g_gen;
    games_cover_flush();      /* the files may have changed */
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        for (int i = 0; i < g_cnt[c]; ++i) free_rom(&g_roms[c][i]);
        g_cnt[c] = 0;
    }
    g_total = g_nroots = g_nseen = 0;
    g_scanned = 1;
    const char *env = getenv("POCKET_ROMS_DIR"), *froot = getenv("POCKET_FILES_ROOT"), *sd2 = getenv("POCKET_SD2_ROOT");
    char p[512];
    if (env && env[0]) scan_root(env);
    if (froot && froot[0]) {
        snprintf(p, sizeof(p), "%.480s/sd1/roms", froot); scan_root(p);
        snprintf(p, sizeof(p), "%.480s/roms", froot);     scan_root(p);
    }
    if (sd2 && sd2[0]) { snprintf(p, sizeof(p), "%.480s/roms", sd2); scan_root(p); }
    if (!getenv("POCKETOS_SNAPSHOT")) {          /* snapshot runs never touch host fallback roots */
        scan_root("/mnt/SD1/roms");
        scan_root("/mnt/ROMS/roms");
        scan_root("/mnt/SD2/roms");
    }
    for (int c = 0; c < GAMES_CON_COUNT; ++c)
        if (g_cnt[c] > 1) qsort(g_roms[c], (size_t)g_cnt[c], sizeof(game_rom_t), cmp_rom);
    for (int c = 0; c < GAMES_CON_COUNT; ++c) {
        g_favs[c] = 0;
        for (int i = 0; i < g_cnt[c]; ++i) g_favs[c] += g_roms[c][i].favorite = g_roms[c][i].favorite != 0;
    }
    games_time_load();
    games_index_write();
    games_done_apply();
    int sys = 0;
    for (int c = 0; c < GAMES_CON_COUNT; ++c) sys += g_cnt[c] > 0;
    home_fact_set(HOME_GAMES, g_total); home_fact_set(HOME_SYSTEMS, sys);
    games_fav_apply();   /* X on this device wins over gamelist.xml */
}

void games_lib_ensure(void) { if (!g_scanned) games_lib_rescan(); }

int games_lib_rom_count(int con) {
    games_lib_ensure();
    return (con < 0 || con >= GAMES_CON_COUNT) ? 0 : g_cnt[con];
}

const game_rom_t *games_lib_roms(int con, int *out_count) {
    games_lib_ensure();
    if (con < 0 || con >= GAMES_CON_COUNT) { if (out_count) *out_count = 0; return NULL; }
    if (out_count) *out_count = g_cnt[con];
    return g_roms[con];
}

int games_lib_favs_in(int con) { return con >= 0 && con < GAMES_CON_COUNT ? g_favs[con] : 0; }

int games_lib_fav_count(void) {
    games_lib_ensure();
    int n = 0;
    for (int c = 0; c < GAMES_CON_COUNT; ++c) n += g_favs[c];
    return n;
}

void games_lib_set_fav(int con, int idx, int on) {
    if (con < 0 || con >= GAMES_CON_COUNT || idx < 0 || idx >= g_cnt[con]) return;
    g_favs[con] += !!on - g_roms[con][idx].favorite;
    g_roms[con][idx].favorite = on != 0;
}

void games_lib_set_done(int con, int idx, int on) { if (con >= 0 && con < GAMES_CON_COUNT && idx >= 0 && idx < g_cnt[con]) g_roms[con][idx].finished = on != 0; }

void games_lib_title(const char *file, char *out, size_t cap) {
    const char *sl = strrchr(file, '/');
    clean_title(sl ? sl + 1 : file, out, cap);
}

const char *games_lib_root(int root_idx) { return (root_idx >= 0 && root_idx < g_nroots) ? g_roots[root_idx] : NULL; }

void games_lib_rom_dir(int con_idx, char *out, size_t cap) {
    snprintf(out, cap, "SD1/roms/%s", games_lib_console(con_idx)->folder);
}

const char *games_lib_rel(const game_rom_t *rom) {
    const char *root = games_lib_root(rom->root);
    size_t n = root ? strlen(root) : 0;
    if (!n || strncmp(rom->path, root, n) != 0 || rom->path[n] != '/') return NULL;
    const char *sl = strchr(rom->path + n + 1, '/');
    return sl ? sl + 1 : NULL;
}
