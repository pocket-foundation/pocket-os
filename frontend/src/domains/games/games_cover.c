/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_cover.h"
#include "domains/games/games_cover_port.h"
#include "domains/games/art_priv.h"
#include "domains/games/games_cover_job.h"
#include "core/dev_mode.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define LRU_SLOTS   COVER_JOB_SLOTS
#define MAX_FILE    (8L * 1024 * 1024)   /* skip bigger art files */

typedef struct { const game_rom_t *rom; SDL_Texture *tex; unsigned stamp; int used; unsigned long key; SDL_Rect src;
                 unsigned serial; int pending; int iw, ih, fam; } slot_t;   /* pending: decoding on the worker */
static slot_t        g_slot[LRU_SLOTS];
static unsigned      g_clock;
static unsigned      g_serial;
static SDL_Renderer *g_r;
static unsigned      g_gen;

unsigned games_cover_gen(void) { return g_gen; }

/* A game is known by its file, never by the address of its record: an effect works on a copy of its own. */
static unsigned long key_of(const char *path) {
    unsigned long key = 5381;
    for (const char *p = path; *p; ++p) key = key * 33u + (unsigned char)*p;
    return key | 1ul;
}
static slot_t *slot_of(const game_rom_t *rom) {
    unsigned long key = key_of(rom->path);
    for (int i = 0; i < LRU_SLOTS; ++i) if (g_slot[i].used && g_slot[i].rom && g_slot[i].key == key) return &g_slot[i];
    return NULL;
}

void games_cover_flush(void) {
    for (int i = 0; i < LRU_SLOTS; ++i) {
        if (g_slot[i].tex) SDL_DestroyTexture(g_slot[i].tex);
        memset(&g_slot[i], 0, sizeof(g_slot[i]));
    }
    g_r = NULL;
    ++g_gen;
    games_cover_port_flush();
    cover_job_cancel_all();   /* queued requests and untaken results go too */
}

void games_cover_cancel(void) {
    cover_job_cancel_all();
    for (int i = 0; i < LRU_SLOTS; ++i)
        if (g_slot[i].pending) memset(&g_slot[i], 0, sizeof(g_slot[i]));   /* asked again when next drawn */
}

/* Where art lives: under a downloaded_media folder, or beside the games. */
static const char *const KINDS[] = {"covers", "3dboxes", "miximages", "screenshots", "titlescreens"};
static const char *const LOCAL[] = {"%s/media/covers", "%s/media/3dboxes", "%s/media/miximages", "%s/images", "%s/covers"};

static int readable(const char *path) {
    struct stat st;
    char p[640];
    snprintf(p, sizeof(p), "%.*s", (int)strcspn(path, "\n"), path);   /* a second name may follow (games_cover_job.h) */
    return stat(p, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && st.st_size <= MAX_FILE;
}

static int try_stem(const char *dir, const char *stem, char *out, size_t cap) {
    static const char *const ex[] = {"png", "jpg", "jpeg"};
    for (int i = 0; i < 3; ++i) {
        if (snprintf(out, cap, "%s/%s.%s", dir, stem, ex[i]) >= (int)cap) continue;
        if (readable(out)) return 1;
    }
    return 0;
}

/* Art for the ROM at `path` = "<root>/<sysdir>/<rel>" of system folder `es`. */
/* `only` (nullable): look for that downloaded_media kind alone ("cover shows"). */
static int find_art_at(const char *root, const char *es, const char *path, const char *only, char *out, size_t cap) {
    size_t rl = strlen(root);
    if (strncmp(path, root, rl) != 0 || path[rl] != '/') return 0;
    const char *sub = path + rl + 1;                      /* "<sysdir>/<rel>" */
    const char *slash = strchr(sub, '/');
    if (!slash) return 0;
    char sysdir[512], rel[400], base[160];
    snprintf(sysdir, sizeof(sysdir), "%.*s", (int)(slash - path), path);   /* root + "/" + sysdir name */
    snprintf(rel, sizeof(rel), "%s", slash + 1);
    char *dot = strrchr(rel, '.');
    if (dot) *dot = '\0';                                  /* rel stem: "Sub/Game" */
    const char *b = strrchr(rel, '/');
    snprintf(base, sizeof(base), "%.159s", b ? b + 1 : rel);
    char dir[640], mroot[2][560];
    const char *rt = root;
    snprintf(mroot[0], sizeof(mroot[0]), "%.240s/../ES-DE/downloaded_media/%.40s", rt, es);
    snprintf(mroot[1], sizeof(mroot[1]), "%.240s/downloaded_media/%.40s", rt, es);
    for (int m = 0; m < 2; ++m)
        for (int k = 0; k < 5; ++k) {
            if (only && strcmp(only, KINDS[k])) continue;
            snprintf(dir, sizeof(dir), "%.560s/%s", mroot[m], KINDS[k]);
            if (access(dir, R_OK) != 0) continue;
            if (try_stem(dir, rel, out, cap) || (b && try_stem(dir, base, out, cap))) return 1;
        }
    if (only) return 0;
    for (int k = 0; k < 5; ++k) {
        snprintf(dir, sizeof(dir), LOCAL[k], sysdir);
        if (try_stem(dir, rel, out, cap) || (b && try_stem(dir, base, out, cap))) return 1;
    }
    return 0;
}

/* A folder holding at least one file that is not hidden. */
static int dir_used(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && de->d_name[0] == '.') {}
    closedir(d);
    return de != NULL;
}

int games_cover_any(int con) {
    int n = 0;
    const game_rom_t *roms = games_lib_roms(con, &n);
    for (int i = 0; i < n; ++i) if (roms[i].image) return 1;
    int seen = -1;
    for (int i = 0; i < n; ++i) {   /* one look per card / rom folder */
        const char *root = games_lib_root(roms[i].root), *sl;
        if (roms[i].root == seen || !root) continue;
        seen = roms[i].root;
        char dir[640], base[560];
        for (int k = 0; k < 10; ++k) {
            snprintf(base, sizeof(base), k < 5 ? "%.240s/../ES-DE/downloaded_media/%.40s" : "%.240s/downloaded_media/%.40s", root, games_lib_console(con)->folder);
            snprintf(dir, sizeof(dir), "%.560s/%s", base, KINDS[k % 5]);
            if (dir_used(dir)) return 1;
        }
        if (!(sl = strchr(roms[i].path + strlen(root) + 1, '/'))) continue;
        snprintf(base, sizeof(base), "%.*s", (int)(sl - roms[i].path), roms[i].path);
        for (int k = 0; k < 5; ++k) { snprintf(dir, sizeof(dir), LOCAL[k], base); if (dir_used(dir)) return 1; }
    }
    return 0;
}

int games_cover_pending(const game_rom_t *rom) {
    const slot_t *s = slot_of(rom);
    return s ? s->pending : 0;
}

/* Locates art for `rom`; 1 and `out` set on success. */
static int find_art(const game_rom_t *rom, char *out, size_t cap) {
    const char *root = games_lib_root(rom->root);
    const char *es = games_lib_console(rom->con)->folder;
    int pref = art_pref_cover();   /* game art > pictures > cover shows */
    if (pref && root && find_art_at(root, es, rom->path, pref == 1 ? "screenshots" : "titlescreens", out, cap)) return 1;
    if (rom->image && readable(rom->image)) { snprintf(out, cap, "%s", rom->image); return 1; }
    if (root && find_art_at(root, es, rom->path, NULL, out, cap)) return 1;
    return strcmp(es, "ports") == 0 && games_cover_port(rom->path, out, cap);   /* PortMaster's own art */
}

/* Art for a ROM known only by its path (recent activity): the first folder
 * named after a system splits it into root and system, no library scan. */
int games_cover_find_path(const char *path, char *out, size_t cap) {
    if (!path || path[0] != '/') return 0;
    for (const char *p = path; (p = strchr(p, '/')) != NULL; ++p) {
        const char *e = strchr(p + 1, '/');
        if (!e) break;
        char name[128], root[512];
        if (e - p - 1 <= 0 || e - p - 1 >= (long)sizeof(name) || p - path >= (long)sizeof(root)) continue;
        snprintf(name, sizeof(name), "%.*s", (int)(e - p - 1), p + 1);
        int con = games_sys_find(name);
        if (con < 0) continue;
        snprintf(root, sizeof(root), "%.*s", (int)(p - path), path);
        if (find_art_at(root[0] ? root : "/", games_lib_console(con)->folder, path, NULL, out, cap)) return 1;
        if (strcmp(games_lib_console(con)->folder, "ports") == 0 && games_cover_port(path, out, cap)) return 1;
    }
    return 0;
}

/* COVER_W x COVER_H ARGB pixels (games_cover_job.c) -> texture; frees px. */
static SDL_Texture *make_tex(SDL_Renderer *r, uint32_t *px) {
    if (!px) return NULL;
    const char *oldq = SDL_GetHint(SDL_HINT_RENDER_SCALE_QUALITY);
    char keep[8];
    snprintf(keep, sizeof(keep), "%s", oldq ? oldq : "0");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");        /* linear when the wall inset-scales the focused cell */
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, COVER_W, COVER_H);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, keep);
    if (t) {
        SDL_UpdateTexture(t, NULL, px, COVER_W * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    free(px);
    return t;
}

static void fill(slot_t *s, SDL_Renderer *r, const cover_art_t *a) {
    s->tex = make_tex(r, a->px);
    s->src = a->src;
    s->iw = a->iw; s->ih = a->ih; s->fam = a->fam;
    s->pending = 0;
}

/* Finished decodes -> textures (stale ones: the slot moved on, dropped). */
static void drain(void) {
    int slot;
    unsigned serial;
    cover_art_t a;
    while (cover_job_take(&slot, &serial, &a)) {
        slot_t *s = &g_slot[slot];
        if (!g_r || !s->used || !s->pending || s->serial != serial) { free(a.px); continue; }
        fill(s, g_r, &a);
    }
}

void games_cover_begin_frame(void) { drain(); }

/* Takes the least recently used slot for a new entry; the art decodes on the
 * worker (snapshots: here, so frames are deterministic). */
static slot_t *claim(SDL_Renderer *r, const game_rom_t *rom, unsigned long key, const char *path) {
    int v = 0;
    for (int i = 0; i < LRU_SLOTS; ++i) {
        if (!g_slot[i].used) { v = i; break; }
        if (g_slot[i].stamp < g_slot[v].stamp) v = i;
    }
    if (g_slot[v].tex) SDL_DestroyTexture(g_slot[v].tex);
    slot_t *s = &g_slot[v];
    *s = (slot_t){rom, NULL, ++g_clock, 1, key, {0, 0, COVER_W, COVER_H}, ++g_serial, 0, 0, 0, 0};
    if (!path) return s;
    if (dev_snapshot_active() || cover_job_post(v, s->serial, path) != 0) {
        cover_art_t a;
        cover_job_decode(path, &a);
        fill(s, r, &a);
    } else s->pending = 1;
    return s;
}

cover_state_t games_cover_look(SDL_Renderer *r, const game_rom_t *rom, int ask, cover_look_t *o) {
    memset(o, 0, sizeof(*o));
    if (ask) games_cover_get_src(r, rom, NULL);
    else if (g_r != r) return COVER_UNKNOWN;
    slot_t *s = slot_of(rom);
    if (!s) return COVER_UNKNOWN;
    s->stamp = ++g_clock;
    *o = (cover_look_t){s->tex, s->src, s->iw, s->ih, s->fam, s->serial};
    return s->pending ? COVER_PENDING : s->tex ? COVER_READY : COVER_NONE;
}

int games_cover_file(const game_rom_t *rom, char *out, size_t cap) { return find_art(rom, out, cap); }

int games_cover_shot(const game_rom_t *rom, char *out, size_t cap) {
    char tile[640];
    if (strcmp(games_lib_console(rom->con)->folder, "ports") != 0 || !games_cover_port_shot(rom->path, out, cap)) return 0;
    return !find_art(rom, tile, sizeof(tile)) || strcmp(tile, out) != 0;
}

SDL_Texture *games_cover_get(SDL_Renderer *r, const game_rom_t *rom) { return games_cover_get_src(r, rom, NULL); }

SDL_Texture *games_cover_get_src(SDL_Renderer *r, const game_rom_t *rom, SDL_Rect *src) {
    if (g_r != r) { games_cover_flush(); g_r = r; }
    drain();
    slot_t *s = slot_of(rom);
    if (s) {
        s->stamp = ++g_clock;
        if (src) *src = s->src;
        return s->tex;
    }
    char path[640];
    s = claim(r, rom, key_of(rom->path), find_art(rom, path, sizeof(path)) ? path : NULL);
    if (src) *src = s->src;
    return s->tex;
}

/* Same LRU, keyed by file path (game art review: held-back art, previews). */
SDL_Texture *games_cover_get_file(SDL_Renderer *r, const char *path) {
    if (!path || !path[0]) return NULL;
    if (g_r != r) { games_cover_flush(); g_r = r; }
    drain();
    unsigned long key = key_of(path);
    for (int i = 0; i < LRU_SLOTS; ++i)
        if (g_slot[i].used && !g_slot[i].rom && g_slot[i].key == key) { g_slot[i].stamp = ++g_clock; return g_slot[i].tex; }
    return claim(r, NULL, key, readable(path) ? path : NULL)->tex;
}

/* Drops one path from the cache (the file changed: accepted, removed, previewed again). */
void games_cover_forget_file(const char *path) {
    if (!path) return;
    unsigned long key = key_of(path);
    for (int i = 0; i < LRU_SLOTS; ++i)
        if (g_slot[i].used && !g_slot[i].rom && g_slot[i].key == key) {
            if (g_slot[i].tex) SDL_DestroyTexture(g_slot[i].tex);
            memset(&g_slot[i], 0, sizeof(g_slot[i]));
        }
}

/* recents_art provider: the path lookup runs again only when the history
 * changes, the decode once (then the LRU serves it). */
SDL_Texture *games_cover_for_recent(SDL_Renderer *r, const recent_item_t *it) {
    static char rom[256], art[640];
    static unsigned rev = ~0u;
    static int found;
    if (it->cat != REC_GAME) return NULL;
    if (rev != recents_rev() || strcmp(rom, it->path) != 0) {
        rev = recents_rev();
        snprintf(rom, sizeof(rom), "%s", it->path);
        found = games_cover_find_path(rom, art, sizeof(art));
    }
    if (!found) return NULL;
    return games_cover_get_file(r, art);
}
