/* SPDX-License-Identifier: AGPL-3.0-only */
#define _XOPEN_SOURCE 700   /* realpath */
#include "domains/games/games_rules.h"
#include "domains/games/games_gamelist.h"
#include "core/disc_refs.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* ---- path -> rom index hash (open addressing, rebuilt per system) ----
 * ASCII case-insensitive, like the exFAT card: an .m3u entry spelled
 * "disc 1.CHD" still hides "Disc 1.chd". */
typedef struct { int *slot; unsigned mask; game_rom_t *roms; } ptab_t;

static int ptab_init(ptab_t *t, game_rom_t *roms, int n) {
    unsigned sz = 16;
    while (sz < (unsigned)n * 2u) sz <<= 1;
    t->slot = malloc(sz * sizeof(int));
    if (!t->slot) return -1;
    memset(t->slot, 0xFF, sz * sizeof(int));
    t->mask = sz - 1; t->roms = roms;
    for (int i = 0; i < n; ++i) {
        unsigned h = disc_path_hash(roms[i].path) & t->mask;
        while (t->slot[h] >= 0) h = (h + 1) & t->mask;
        t->slot[h] = i;
    }
    return 0;
}

static int ptab_find(const ptab_t *t, const char *path) {
    unsigned h = disc_path_hash(path) & t->mask;
    while (t->slot[h] >= 0) {
        if (strcasecmp(t->roms[t->slot[h]].path, path) == 0) return t->slot[h];
        h = (h + 1) & t->mask;
    }
    return -1;
}

/* ---- multi-disc rules (core/disc_refs.h) ---- */
typedef struct { const ptab_t *t; unsigned char *hide; } hidectx_t;

static void hide_path(const ptab_t *t, unsigned char *hide, const char *p) {
    int i = p[0] ? ptab_find(t, p) : -1;
    if (i < 0) {   /* an absolute entry through another spelling of the root (symlink) */
        char real[PATH_MAX];
        if (p[0] && realpath(p, real)) i = ptab_find(t, real);
    }
    if (i >= 0) hide[i] = 1;
}

static void hide_ref(const char *abs_path, void *ud) { hidectx_t *h = ud; hide_path(h->t, h->hide, abs_path); }

/* base with its extension swapped: "Game.cue" -> "Game.bin" */
static void hide_swap(const ptab_t *t, unsigned char *hide, const char *base, const char *ext) {
    char p[512];
    snprintf(p, sizeof(p), "%s", base);
    char *dot = strrchr(p, '.');
    if (!dot || (size_t)(dot - p) + strlen(ext) + 1 >= sizeof(p)) return;
    strcpy(dot, ext);
    hide_path(t, hide, p);
}

/* Discs an .m3u lists, and the tracks behind each listed .cue (they may sit in a
 * folder the scan skips, or have a name the cue rule below never sees). */
static void rule_m3u(const ptab_t *t, unsigned char *hide, const game_rom_t *m) {
    hidectx_t h = {t, hide};
    disc_m3u_each(m->path, hide_ref, &h);
}

static void rule_cue(const ptab_t *t, unsigned char *hide, const game_rom_t *c) {
    hidectx_t h = {t, hide};
    disc_cue_each(c->path, hide_ref, &h);
    hide_swap(t, hide, c->path, ".bin");
}

/* ---- gamelist ---- */
typedef struct {
    game_rom_t *roms; unsigned char *hide; const ptab_t *tab;
    const char *sysdir;
} glctx_t;

static void resolve_media(const char *sysdir, const char *raw, char *out, size_t cap) {
    const char *home = getenv("HOME");
    if (raw[0] == '~' && raw[1] == '/' && home && home[0]) snprintf(out, cap, "%s/%s", home, raw + 2);
    else if (raw[0] == '/') snprintf(out, cap, "%s", raw);
    else {
        while (raw[0] == '.' && raw[1] == '/') raw += 2;
        snprintf(out, cap, "%s/%s", sysdir, raw);
    }
}

static void gl_apply(const gamelist_entry_t *e, void *ud) {
    glctx_t *g = ud;
    char full[512];
    resolve_media(g->sysdir, e->path, full, sizeof(full));
    int i = ptab_find(g->tab, full);
    if (i < 0) return;
    game_rom_t *r = &g->roms[i];
    if (e->name[0]) snprintf(r->title, sizeof(r->title), "%.95s", e->name);
    if (e->hidden) g->hide[i] = 1;
    if (e->favorite) r->favorite = 1;
    if (e->playcount) r->playcount = (unsigned short)(e->playcount > 65535 ? 65535 : e->playcount);
    if (e->lastplayed) r->lastplayed = e->lastplayed;
    if (e->year) r->year = (unsigned short)e->year;
    if (e->genre[0]) { free(r->genre); r->genre = strdup(e->genre); }
    if (e->dev[0] || e->pub[0]) { free(r->maker); r->maker = strdup(e->dev[0] ? e->dev : e->pub); }
    if (e->players[0]) snprintf(r->players, sizeof(r->players), "%.7s", e->players);
    if (e->image[0]) {
        char img[512];
        resolve_media(g->sysdir, e->image, img, sizeof(img));
        free(r->image);
        r->image = strdup(img);
    }
}

static void apply_gamelist(glctx_t *g, const char *file) {
    if (access(file, R_OK) == 0) games_gamelist_parse(file, gl_apply, g);
}

void games_rules_apply(game_rom_t *roms, int n, unsigned char *hide,
                       const char *sysdir, const char *root, const char *sysname) {
    if (n <= 0) return;
    ptab_t t;
    if (ptab_init(&t, roms, n) != 0) return;
    for (int i = 0; i < n; ++i) {
        if (!strcmp(roms[i].ext, "M3U")) rule_m3u(&t, hide, &roms[i]);
        else if (!strcmp(roms[i].ext, "CUE")) rule_cue(&t, hide, &roms[i]);
        else if (!strcmp(roms[i].ext, "CCD")) hide_swap(&t, hide, roms[i].path, ".img");
        else if (!strcmp(roms[i].ext, "MDS")) hide_swap(&t, hide, roms[i].path, ".mdf");
    }
    glctx_t g = {roms, hide, &t, sysdir};
    char p[512];
    snprintf(p, sizeof(p), "%s/gamelist.xml", sysdir);
    apply_gamelist(&g, p);
    snprintf(p, sizeof(p), "%s/gamelists/%s/gamelist.xml", root, sysname);
    apply_gamelist(&g, p);
    snprintf(p, sizeof(p), "%s/../ES-DE/gamelists/%s/gamelist.xml", root, sysname);
    apply_gamelist(&g, p);
    free(t.slot);
}
