/* SPDX-License-Identifier: AGPL-3.0-only */
/* BIOS table + check. Names, sizes and MD5s: libretro core docs (docs.libretro.com/library/<core>)
 * cross-checked with libretro-database dat/System.dat. Where the two disagree both MD5s are
 * accepted (bios_CD_U.bin, bios_MD.bin). Only cores PocketOS ships (docs/libretro-cores.md). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_bios.h"
#include "domains/games/games_library.h"
#include "domains/games/games_md5.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/fsx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define PSX(n, m) {n, 524288, {m, NULL}}
static const bios_group_t GROUPS[] = {
    /* pcsx_rearmed: built-in HLE BIOS runs most games; a real one is more compatible. */
    {"psx", NULL, BIOS_OPTIONAL, 1, 0, {PSX("scph5501.bin", "490f666e1afb15b7362b406ed1cea246"),
        PSX("scph5500.bin", "8dd7d5296a650fac7319bce665a6a53c"), PSX("scph5502.bin", "32736f17079d0b2b7024407c39bd3050"),
        PSX("scph1001.bin", "924e392ed05558ffdb115408c263dccf"), PSX("scph101.bin", "6e3735ff4c7dc899ee98981385f6f3d0"),
        PSX("scph7001.bin", "1e68c231d0896b7eadcad1d7d8e76129")}},
    /* yabasanshiro: stops without one (its built-in one is for debugging only); the first it finds, of any region. */
    {"saturn", NULL, BIOS_ANY, 0, 0, {{"saturn_bios.bin", 524288, {"af5828fdff51384f99b3c4926be27762", NULL}},
        {"sega_101.bin", 524288, {"85ec9ca47d8f6807718151cbcca8b964", NULL}}, {"mpr-17933.bin", 524288, {"3240872c70984b6cbfda1586cab68dbe", NULL}}}},
    /* flycast: built-in HLE BIOS. */
    {"dreamcast", NULL, BIOS_OPTIONAL, 1, 0, {{"dc/dc_boot.bin", 2097152, {"e10c53c2f8b90bab96ead2d368858623", NULL}}}},
    {"gba", NULL, BIOS_OPTIONAL, 1, 0, {{"gba_bios.bin", 16384, {"a860e8c0b6d573d191e4ec7db1b1e4f6", NULL}}}},
    {"gb", NULL, BIOS_OPTIONAL, 1, 0, {{"gb_bios.bin", 256, {"32fbbd84168d3482956eb3c5051637f5", NULL}}}},
    {"gbc", NULL, BIOS_OPTIONAL, 1, 0, {{"gbc_bios.bin", 2304, {"dbfce9db9deaa2567f6a84fde55f9680", NULL}}}},
    /* nestopia: Famicom Disk System games need the disk BIOS (also .fds files in nes/). */
    {"fds", NULL, BIOS_REQUIRED, 0, 0, {{"disksys.rom", 8192, {"ca30b50f880eb660a320674ed365ef7a", NULL}}}},
    {"nes", ".fds", BIOS_REQUIRED, 0, 0, {{"disksys.rom", 8192, {"ca30b50f880eb660a320674ed365ef7a", NULL}}}},
    /* genesis_plus_gx: one CD BIOS per region; any one starts games of its region. */
    {"segacd", NULL, BIOS_ANY, 0, 0, {{"bios_CD_U.bin", 131072, {"2efd74e3232ff260e371b99f84024f7f", "854b9150240a198070150e4566ae1290"}},
        {"bios_CD_E.bin", 131072, {"e66fa1dc5820d254611fdcdba0662372", NULL}},
        {"bios_CD_J.bin", 131072, {"278a9397d192149e84e820ac621a8edd", NULL}}}},
    {"mastersystem", NULL, BIOS_OPTIONAL, 1, 0, {{"bios_U.sms", 8192, {"840481177270d5642a14ca71ee72844c", NULL}},
        {"bios_E.sms", 8192, {"840481177270d5642a14ca71ee72844c", NULL}}, {"bios_J.sms", 8192, {"24a519c53f67b00640d0048ef7089105", NULL}}}},
    {"gamegear", NULL, BIOS_OPTIONAL, 1, 0, {{"bios.gg", 1024, {"672e104c3be3a238301aceffc3b23fd6", NULL}}}},
    {"megadrive|genesis", NULL, BIOS_OPTIONAL, 1, 0, {{"bios_MD.bin", 2048, {"45e298905a08f9cfb38fd504cd6dbc84", "d3293ebaaa7f4eb2a6766b68a0fb4609"}}}},
    /* beetle-pce-fast: CD games need System Card 3; HuCards need nothing. */
    {"pcenginecd", NULL, BIOS_REQUIRED, 0, 0, {{"syscard3.pce", 262144, {"38179df8f4ac870017db21ebcbf53114", NULL}}}},
    {"pcengine", ".cue|.ccd|.chd|.m3u", BIOS_REQUIRED, 0, 0, {{"syscard3.pce", 262144, {"38179df8f4ac870017db21ebcbf53114", NULL}}}},
    {"pcenginecd", NULL, BIOS_OPTIONAL, 1, 0, {{"syscard2.pce", 262144, {"3cdd6614a918616bfc41c862e889dd79", NULL}},
        {"syscard1.pce", 262144, {"2b7ccb3d86baa18f6402c176f3065082", NULL}}, {"gexpress.pce", 32768, {"6d2cb14fc3e1f65ceb135633d1694122", NULL}}}},
    {"atarilynx", NULL, BIOS_REQUIRED, 0, 0, {{"lynxboot.img", 512, {"fcd403db69f54290b51035d82f835e7b", NULL}}}},
    {"atari7800", NULL, BIOS_OPTIONAL, 1, 0, {{"7800 BIOS (U).rom", 4096, {"0763f1ffb006ddbe32e52d497ee848ae", NULL}},
        {"7800 BIOS (E).rom", 16384, {"397bb566584be7b9764e7a68974c4263", NULL}}}},
    /* fbneo: the Neo Geo BIOS set; zips differ by romset version, so existence only. */
    {"neogeo", NULL, BIOS_REQUIRED, 0, 1, {{"neogeo.zip", 0, {NULL, NULL}}}},
    /* sound samples a few classic arcade games use (FBNeo: <system>/fbneo/samples, MAME 2003-Plus:
     * <system>/mame2003-plus/samples). A name ending in "/" is a folder: present or not, never
     * blocking (Neo Geo and CPS1-3 use none). */
    {"fbneo|arcade", NULL, BIOS_OPTIONAL, 1, 0, {{"fbneo/samples/", 0, {NULL, NULL}}}},
    /* the user's own PICO-8 (games_pico8.c): no fixed version, so existence only. */
    {"pico8", NULL, BIOS_OPTIONAL, 1, 0, {{"pico8_64", 0, {NULL, NULL}}, {"pico8.dat", 0, {NULL, NULL}}}},
    {"mame", NULL, BIOS_OPTIONAL, 1, 0, {{"mame2003-plus/samples/", 0, {NULL, NULL}}}},
};
#define NGROUPS ((int)(sizeof(GROUPS) / sizeof(GROUPS[0])))

static int in_list(const char *list, const char *s) {
    size_t n = strlen(s);
    for (const char *p = list; p && *p;) {
        const char *bar = strchr(p, '|');
        size_t len = bar ? (size_t)(bar - p) : strlen(p);
        if (len == n && strncasecmp(p, s, n) == 0) return 1;
        p = bar ? bar + 1 : NULL;
    }
    return 0;
}

int games_bios_groups(const char *system, const bios_group_t **out, int cap) {
    int n = 0;
    for (int i = 0; i < NGROUPS && n < cap; ++i) if (system && in_list(GROUPS[i].systems, system)) out[n++] = &GROUPS[i];
    return n;
}

/* ---- MD5 cache: "<size> <mtime> <md5> <path>" lines ---- */
#define CACHE_MAX 64
static struct { char path[320]; long long size, mtime; char md5[33]; } g_cache[CACHE_MAX];
static int g_ncache = -1;

static void cache_path(char *out, size_t cap) {
    char d[480]; prefs_dir(d, sizeof(d));
    snprintf(out, cap, "%s/bios-md5.cache", d[0] ? d : "/tmp");
}

static void cache_load(void) {
    g_ncache = 0;
    char p[512]; cache_path(p, sizeof(p));
    FILE *fp = fopen(p, "r");
    if (!fp) return;
    char line[420];
    while (g_ncache < CACHE_MAX && fgets(line, sizeof(line), fp)) {
        int off = 0;
        if (sscanf(line, "%lld %lld %32s %n", &g_cache[g_ncache].size, &g_cache[g_ncache].mtime, g_cache[g_ncache].md5, &off) < 3 || off <= 0) continue;
        line[strcspn(line, "\n")] = '\0';
        snprintf(g_cache[g_ncache].path, sizeof(g_cache[0].path), "%s", line + off);
        ++g_ncache;
    }
    fclose(fp);
}

static void cache_save(void) {
    if (dev_snapshot_active()) return;
    char p[512]; cache_path(p, sizeof(p));
    fsx_out_t o;
    FILE *fp = fsx_begin(&o, p);
    if (!fp) return;
    for (int i = 0; i < g_ncache; ++i) fprintf(fp, "%lld %lld %s %s\n", g_cache[i].size, g_cache[i].mtime, g_cache[i].md5, g_cache[i].path);
    fsx_commit(&o, 0);
}

static int md5_cached(const char *path, const struct stat *st, char out[33]) {
    if (g_ncache < 0) cache_load();
    for (int i = 0; i < g_ncache; ++i)
        if (strcmp(g_cache[i].path, path) == 0) {
            if (g_cache[i].size == (long long)st->st_size && g_cache[i].mtime == (long long)st->st_mtime) { memcpy(out, g_cache[i].md5, 33); return 0; }
            g_cache[i] = g_cache[--g_ncache];   /* stale: drop and rehash */
            break;
        }
    if (games_md5_file(path, out) != 0) return -1;
    if (g_ncache == CACHE_MAX) memmove(&g_cache[0], &g_cache[1], sizeof(g_cache[0]) * (CACHE_MAX - 1)), --g_ncache;
    snprintf(g_cache[g_ncache].path, sizeof(g_cache[0].path), "%.319s", path);
    g_cache[g_ncache].size = (long long)st->st_size; g_cache[g_ncache].mtime = (long long)st->st_mtime;
    memcpy(g_cache[g_ncache].md5, out, 33); ++g_ncache;
    cache_save();
    return 0;
}

void games_bios_dir(char *out, size_t cap) {
    const char *base = getenv("POCKET_FILES_ROOT");
    if (!base || !base[0] || access(base, W_OK) != 0) base = "/tmp/pocketos";   /* same rule as retroarch.c */
    snprintf(out, cap, "%.400s/bios", base);
}

int games_bios_file_status(const bios_group_t *g, int file, const char *rom_dir) {
    const bios_file_t *f = &g->files[file];
    char dir[420], p[3][720];
    int np = 0;
    games_bios_dir(dir, sizeof(dir));
    size_t fl = strlen(f->name);
    if (fl && f->name[fl - 1] == '/') {   /* a folder (samples): there or not */
        struct stat ds;
        snprintf(p[0], sizeof(p[0]), "%s/%s", dir, f->name);
        return stat(p[0], &ds) == 0 && S_ISDIR(ds.st_mode) ? BIOS_OK : BIOS_MISSING;
    }
    snprintf(p[np++], sizeof(p[0]), "%s/%s", dir, f->name);
    if (g->near_rom) {
        snprintf(p[np++], sizeof(p[0]), "%s/fbneo/%s", dir, f->name);
        if (rom_dir && rom_dir[0]) snprintf(p[np++], sizeof(p[0]), "%.400s/%s", rom_dir, f->name);
    }
    int bad = 0;
    for (int i = 0; i < np; ++i) {
        struct stat st;
        if (stat(p[i], &st) != 0 || !S_ISREG(st.st_mode)) continue;
        if (!f->md5[0]) return BIOS_OK;
        char sum[33];
        if ((f->size && (unsigned long long)st.st_size != f->size) || md5_cached(p[i], &st, sum) != 0) { bad = 1; continue; }
        if (strcmp(sum, f->md5[0]) == 0 || (f->md5[1] && strcmp(sum, f->md5[1]) == 0)) return BIOS_OK;
        bad = 1;
    }
    return bad ? BIOS_BAD : BIOS_MISSING;
}

static void add_name(char *names, size_t cap, const char *nm, int last_or) {
    size_t l = strlen(names);
    if (l + strlen(nm) + 6 >= cap) return;
    snprintf(names + l, cap - l, "%s%s", !l ? "" : last_or ? " or " : ", ", nm);
}

/* Group verdict: BIOS_OK / BIOS_MISSING / BIOS_BAD; names of the files to ask for
 * (the mismatching ones when that is the problem, else the missing ones). */
static int group_status(const bios_group_t *g, const char *rom_dir, char *names, size_t cap) {
    int n = 0, ok = 0, bad = 0, miss = 0, st[BIOS_MAX_FILES];
    while (n < BIOS_MAX_FILES && g->files[n].name) ++n;
    for (int i = 0; i < n; ++i) {
        st[i] = games_bios_file_status(g, i, rom_dir);
        ok += st[i] == BIOS_OK; bad += st[i] == BIOS_BAD; miss += st[i] == BIOS_MISSING;
    }
    int res = g->need == BIOS_ANY ? (ok ? BIOS_OK : bad ? BIOS_BAD : BIOS_MISSING)
                                  : (miss ? BIOS_MISSING : bad ? BIOS_BAD : BIOS_OK);
    if (!names || !cap) return res;
    names[0] = '\0';
    int want = res == BIOS_BAD ? BIOS_BAD : BIOS_MISSING, left = 0;
    for (int i = 0; i < n; ++i) left += st[i] == want;
    for (int i = 0; i < n; ++i)
        if (st[i] == want) add_name(names, cap, g->files[i].name, --left == 0 && g->need == BIOS_ANY);
    return res;
}

static signed char g_sys[GAMES_CON_COUNT];   /* BIOS_SYS_* + 0 = never scanned */
static unsigned char g_scanned[GAMES_CON_COUNT];

static void first_rom_dir(int con, char *out, size_t cap) {
    int n = 0;
    const game_rom_t *roms = games_lib_roms(con, &n);
    out[0] = '\0';
    if (n <= 0) return;
    snprintf(out, cap, "%s", roms[0].path);
    char *sl = strrchr(out, '/');
    if (sl) *sl = '\0';
}

void games_bios_scan(int con) {
    if (con < 0 || con >= GAMES_CON_COUNT) return;
    const bios_group_t *gs[8];
    int n = games_bios_groups(games_lib_console(con)->folder, gs, 8), sys = BIOS_SYS_NONE;
    char rd[400]; first_rom_dir(con, rd, sizeof(rd));
    for (int i = 0; i < n; ++i) {
        if (gs[i]->need == BIOS_OPTIONAL || gs[i]->exts) continue;
        int st = group_status(gs[i], rd, NULL, 0);
        int s = st == BIOS_OK ? BIOS_SYS_OK : st == BIOS_BAD ? BIOS_SYS_BAD : BIOS_SYS_MISSING;
        if (sys == BIOS_SYS_NONE || sys == BIOS_SYS_OK || s == BIOS_SYS_MISSING) sys = s;
    }
    g_sys[con] = (signed char)sys; g_scanned[con] = 1;
}

int games_bios_sys_status(int con) {
    if (con < 0 || con >= GAMES_CON_COUNT || !g_scanned[con]) return BIOS_SYS_UNKNOWN;
    return g_sys[con];
}

static unsigned char g_bad_ok[GAMES_CON_COUNT];   /* "start anyway" picked on a mismatching file */

void games_bios_invalidate(void) { memset(g_scanned, 0, sizeof(g_scanned)); memset(g_bad_ok, 0, sizeof(g_bad_ok)); }
void games_bios_accept_bad(int con) { if (con >= 0 && con < GAMES_CON_COUNT) g_bad_ok[con] = 1; }

int games_bios_launch(int con, const char *rom_path, char *files, size_t cap, int *hle) {
    const bios_group_t *gs[8];
    int n = games_bios_groups(games_lib_console(con)->folder, gs, 8), res = BIOS_OK;
    char rd[400] = "";
    if (rom_path) { snprintf(rd, sizeof(rd), "%s", rom_path); char *sl = strrchr(rd, '/'); if (sl) *sl = '\0'; }
    const char *dot = rom_path ? strrchr(rom_path, '.') : NULL;
    if (files && cap) files[0] = '\0';
    *hle = 1;
    for (int i = 0; i < n; ++i) {
        if (gs[i]->need == BIOS_OPTIONAL) continue;
        if (gs[i]->exts && (!dot || !in_list(gs[i]->exts, dot))) continue;
        char names[160];
        int st = group_status(gs[i], rd, names, sizeof(names));
        if (st == BIOS_OK || (res == BIOS_MISSING && st == BIOS_BAD)) continue;
        res = st;
        *hle = gs[i]->hle;
        if (files) snprintf(files, cap, "%s", names);
    }
    return res == BIOS_BAD && con >= 0 && con < GAMES_CON_COUNT && g_bad_ok[con] ? BIOS_OK : res;
}
