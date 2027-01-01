/* SPDX-License-Identifier: AGPL-3.0-only */
/* A game on Home's big tile: the picture of where it was left, else its cover whole on a mat; read on a
 * worker, one kept per game shown. The library need not be scanned for it: the path says the system. */
#include "domains/games/games_home.h"
#include "core/dev_mode.h"
#include "core/home_data.h"
#include "core/job1.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_cover_job.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_saves.h"
#include "domains/games/games_shot.h"
#include "domains/games/games_state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEEP 3
#define MAT  0xFF2C2E31u

typedef struct {
    char      path[sizeof(((game_rom_t *)0)->path)];
    time_t    at;                      /* of its save: a newer one is a new picture */
    char      shot[800], cover[640];   /* "" = not to be used */
    int       w, h;
    uint32_t *px;                      /* w x h; NULL = nothing to show */
} bake_t;
typedef struct { char path[sizeof(((game_rom_t *)0)->path)]; time_t at; int w, h; SDL_Texture *t; Uint32 used; } pic_t;   /* t NULL: it has none */

static pic_t         g_pic[KEEP];
static SDL_Renderer *g_r;
static Uint32        g_tick;

static void put_cover(bake_t *b) {
    int w = b->w - 40, h = b->h - 28;
    uint32_t *c = cover_job_fit_decode(b->cover, &w, &h);
    if (!c) return;
    b->px = malloc((size_t)b->w * (size_t)b->h * 4);
    for (int i = 0; b->px && i < b->w * b->h; ++i) b->px[i] = MAT;
    int x0 = (b->w - w) / 2, y0 = (b->h - h) / 2;
    for (int y = 0; b->px && y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32_t p = c[(size_t)y * (size_t)w + (size_t)x], k = p >> 24, *d = &b->px[(size_t)(y0 + y) * (size_t)b->w + (size_t)(x0 + x)], o = 0xFF000000u;
            for (int sh = 0; sh < 24; sh += 8) o |= ((p >> sh & 255) * k + (*d >> sh & 255) * (255 - k) + 127) / 255 << sh;
            *d = o;
        }
    free(c);
}

/* The middle of the saved screen, as wide as the tile. */
static int put_shot(bake_t *b) {
    shot_t s;
    int small, fh = b->w * 3 / 4;
    if (!games_shot_read(b->shot, &s, &small)) return 0;
    if (fh < b->h) fh = b->h;
    uint32_t *full = malloc((size_t)b->w * (size_t)fh * 4);
    b->px = full ? malloc((size_t)b->w * (size_t)b->h * 4) : NULL;
    if (b->px) {
        games_shot_fit(&s, full, b->w, fh, !small);
        memcpy(b->px, full + (size_t)((fh - b->h) / 2) * (size_t)b->w, (size_t)b->w * (size_t)b->h * 4);
    }
    free(full);
    games_shot_free(&s);
    return b->px != NULL;
}

static void bake(void *job) {
    bake_t *b = job;
    b->px = NULL;
    if (b->shot[0] && put_shot(b)) return;
    if (b->cover[0]) put_cover(b);
}

static void drop(void *job) { bake_t *b = job; free(b->px); b->px = NULL; }
static job1_t W = {.name = "home-game", .stack = 1 << 20, .size = sizeof(bake_t), .run = bake, .drop = drop};

void games_home_shutdown(void) {
    job1_stop(&W);
    for (int i = 0; i < KEEP; ++i) if (g_pic[i].t) SDL_DestroyTexture(g_pic[i].t);
    memset(g_pic, 0, sizeof(g_pic));
    g_r = NULL;
}

static pic_t *find(const char *path, time_t at, int w, int h) {
    for (int i = 0; i < KEEP; ++i)
        if (g_pic[i].used && g_pic[i].at == at && g_pic[i].w == w && g_pic[i].h == h && strcmp(g_pic[i].path, path) == 0) return &g_pic[i];
    return NULL;
}

static void put(SDL_Renderer *r, bake_t *b) {
    pic_t *p = &g_pic[0];
    for (int i = 1; i < KEEP; ++i) if (g_pic[i].used < p->used) p = &g_pic[i];
    if (p->t) SDL_DestroyTexture(p->t);
    memset(p, 0, sizeof(*p));
    if (b->px && (p->t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, b->w, b->h)) != NULL) {
        SDL_UpdateTexture(p->t, NULL, b->px, b->w * 4);
        SDL_SetTextureBlendMode(p->t, SDL_BLENDMODE_NONE);
    }
    free(b->px);
    b->px = NULL;
    snprintf(p->path, sizeof(p->path), "%s", b->path);
    p->at = b->at; p->w = b->w; p->h = b->h; p->used = ++g_tick;
}

/* The system named by a folder of the path, -1 = none. */
static int con_of(const char *path) {
    int con = -1;
    for (const char *p = path; con < 0 && (p = strchr(p, '/')) != NULL; ++p) {
        const char *e = strchr(p + 1, '/');
        char name[128];
        if (!e) break;
        if (e - p - 1 <= 0 || e - p - 1 >= (long)sizeof(name)) continue;
        snprintf(name, sizeof(name), "%.*s", (int)(e - p - 1), p + 1);
        con = games_sys_find(name);
    }
    return con;
}

static void home_pic(SDL_Renderer *r, const recent_item_t *it, int w, int h, home_game_t *out) {
    static game_rom_t rom;
    int con = con_of(it->path);
    if (con < 0 || strlen(it->path) >= sizeof(rom.path)) return;
    memset(&rom, 0, sizeof(rom));
    snprintf(rom.path, sizeof(rom.path), "%s", it->path);
    rom.con = (unsigned short)con;
    snprintf(out->tag, sizeof(out->tag), "%s", games_lib_console(con)->tag);
    games_when_text(&rom, out->when, sizeof(out->when));
    if (g_r != r) { memset(g_pic, 0, sizeof(g_pic)); g_r = r; }
    bake_t b;
    if (job1_take(&W, &b)) put(r, &b);
    time_t at = games_has_spot(&rom) ? games_saved_at(&rom) : 0;
    pic_t *p = find(rom.path, at, w, h);
    if (p) { p->used = ++g_tick; out->pic = p->t; return; }
    if (!dev_snapshot_active() && !job1_idle(&W)) return;
    memset(&b, 0, sizeof(b));
    snprintf(b.path, sizeof(b.path), "%s", rom.path);
    b.at = at; b.w = w; b.h = h;
    if (at) games_saves_thumb_path(&rom, b.shot, sizeof(b.shot));
    if (b.shot[0] && games_state_writes(b.shot)) return;   /* its picture is being written */
    if (!games_cover_find_path(rom.path, b.cover, sizeof(b.cover))) b.cover[0] = '\0';
    if (!dev_snapshot_active()) { job1_submit(&W, &b); return; }
    bake(&b);
    put(r, &b);
    if ((p = find(rom.path, at, w, h)) != NULL) out->pic = p->t;
}

void games_home_register(void) { home_game_register(home_pic); }
