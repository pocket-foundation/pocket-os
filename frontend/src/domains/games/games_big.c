/* SPDX-License-Identifier: AGPL-3.0-only */
/* The big picture view of a system: covers, caption and the line of letters (games_big.h). */
#include "domains/games/games_big.h"
#include "core/dev_mode.h"
#include "core/draw.h"
#include "core/job1.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_cover_job.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_hero.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_letters.h"
#include "domains/games/games_look.h"
#include "domains/games/games_ui.h"
#include "domains/games/games_wall_con.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BW    600   /* the box of a cover: a wide one is as wide, all others as tall */
#define BH    384
#define TOP   158
#define BOX_H (ui_dots() ? GAMES_BIG_H : BH)
#define GAP   28
#define RAD   16
#define SIDE  3     /* covers kept on each side: two can be seen, the next one is on its way */
#define KEEP  (2 * SIDE + 1)
#define DARK  165   /* how dark the covers beside it are, of 255 */
#define SLIDE_MS 180
#define RUNS  28

/* ---- covers ---- */

typedef struct { Uint32 key; char path[640]; SDL_Color ground; int tall, w, h; uint32_t *px; } bake_t;
typedef struct { Uint32 key, used; SDL_Texture *t; int w, h; } card_t;   /* t NULL: this game has no cover */

static card_t        g_card[KEEP];
static SDL_Renderer *g_r;
static Uint32        g_tick, g_seen;
static motion_t      g_pos;
static int           g_tab = -1;

static void bake(void *job) {   /* the corners are the page's own colour: the picture is copied, never blended */
    bake_t *b = job;
    b->w = BW; b->h = b->tall;
    b->px = cover_job_fit_decode(b->path, &b->w, &b->h);
    const uint32_t g[3] = {b->ground.b, b->ground.g, b->ground.r};
    for (int y = 0; b->px && y < b->h; ++y)
        for (int x = 0; x < b->w; ++x) {
            uint32_t *d = &b->px[(size_t)y * (size_t)b->w + (size_t)x], p = *d, o = 0xFF000000u;
            int corner = (x < RAD || x >= b->w - RAD) && (y < RAD || y >= b->h - RAD);
            uint32_t k = corner ? (uint32_t)((float)(p >> 24) * glook_cov(x, y, b->w, b->h, RAD) + 0.5f) : p >> 24;
            for (int i = 0; i < 3; ++i) o |= ((p >> (8 * i) & 255) * k + g[i] * (255 - k) + 127) / 255 << (8 * i);
            *d = o;
        }
}

static void drop(void *job) { bake_t *b = job; free(b->px); b->px = NULL; }
static job1_t W = {.name = "big-cover", .stack = 1 << 20, .size = sizeof(bake_t), .run = bake, .drop = drop};

static void forget(void) {
    for (int i = 0; i < KEEP; ++i) if (g_card[i].t) SDL_DestroyTexture(g_card[i].t);
    memset(g_card, 0, sizeof(g_card));
    g_seen = 0;
    g_tab = -1;
}

void games_big_shutdown(void) { job1_stop(&W); forget(); }
void games_big_tick(void) { if (g_seen && SDL_GetTicks() - g_seen > 3000) forget(); }

static Uint32 key_of(const game_rom_t *rom) { return glook_hash(rom->path, games_cover_gen() * 4u + (Uint32)(ui_dots() * (1 + ui_light())) + 11u) | 1u; }

static card_t *find(Uint32 key) {
    for (int i = 0; i < KEEP; ++i) if (g_card[i].key == key) return &g_card[i];
    return NULL;
}

/* Into the place used longest ago; takes px. */
static void put(SDL_Renderer *r, bake_t *b) {
    card_t *c = &g_card[0];
    for (int i = 1; i < KEEP; ++i) if (g_card[i].used < c->used) c = &g_card[i];
    if (c->t) SDL_DestroyTexture(c->t);
    *c = (card_t){b->key, ++g_tick, NULL, b->w, b->h};
    if (b->px && (c->t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, b->w, b->h)) != NULL) {
        SDL_UpdateTexture(c->t, NULL, b->px, b->w * 4);
        SDL_SetTextureBlendMode(c->t, SDL_BLENDMODE_NONE);
    }
    drop(b);
}

static void want(SDL_Renderer *r, const theme_t *th, const game_rom_t *rom) {
    bake_t b;
    if (find(key_of(rom)) || (!dev_snapshot_active() && !job1_idle(&W))) return;
    memset(&b, 0, sizeof(b));
    b.key = key_of(rom);
    b.ground = th->bg;
    b.tall = BOX_H;
    if (!games_cover_file(rom, b.path, sizeof(b.path))) { put(r, &b); return; }
    if (dev_snapshot_active()) { bake(&b); put(r, &b); }
    else job1_submit(&W, &b);
}

/* The size of a game's picture; before it is read, and without one, its system's usual box. */
static void size_of(const game_rom_t *rom, int *w, int *h) {
    const card_t *c = find(key_of(rom));
    if (c && c->t) { *w = c->w; *h = c->h; }
    else cover_job_fit(glook_ratio(rom->con), 100, BW, BOX_H, w, h);
}

static void draw_cover(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const game_rom_t *rom, int cx, float d) {
    int w, h;
    size_of(rom, &w, &h);
    SDL_Rect q = {cx - w / 2, TOP + BH - h, w, h};
    if (q.x >= SCREEN_W || q.x + w <= 0) return;
    const card_t *c = find(key_of(rom));
    if (c && c->t) SDL_RenderCopy(r, c->t, NULL, &q);
    else {
        draw_rrect(r, q.x, q.y, w, h, RAD, th->surface);
        if (c) gui_wrap(r, f, rom->title, q.x + 24, q.y + 24, w - 48, ui_px(26), ui_px(34), 6, FONT_SEMIBOLD, th->text);
    }
    if (d <= 0.01f) return;
    SDL_Color v = th->bg;
    v.a = (Uint8)(DARK * (d < 1 ? d : 1) + 0.5f);
    draw_rect(r, q.x, q.y, w, h, v);
}

/* ---- words ---- */

static void add(char *s, size_t cap, const char *t) {
    size_t l = strlen(s);
    if (t[0] && l < cap) snprintf(s + l, cap - l, "%s%s", l ? " \xC2\xB7 " : "", t);
}

static void caption(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const game_rom_t *rom, int name_sys, int rest) {
    const game_facts_t *k = games_facts(rom, rest);
    int px = ui_px(30), sx = ui_px(22), heart = rom->favorite ? 38 : 0, cy = TOP + BH + 38;
    int max = 960 - heart, tw;
    while ((tw = font_measure(f, rom->title, px, FONT_BOLD)) > max && px > 24) --px;   /* a long name gives way before it is cut */
    if (tw > max) tw = max;
    int x = (SCREEN_W - tw - heart) / 2;
    font_draw_ellipsis(f, r, rom->title, x, kb_ty(cy, px), tw + 2, px, FONT_BOLD, th->text);
    if (heart) games_icon_draw(r, GICON_HEART, 26, x + tw + 12, cy - 13, th->danger_ink);
    char s[200] = "", t[64] = "", why[64] = "";
    if (name_sys) add(s, sizeof(s), games_wall_label(rom->con));
    add(s, sizeof(s), k->meta);
    if (rom->finished) add(s, sizeof(s), "Finished");
    if (k->time[0]) snprintf(t, sizeof(t), "Played %s", k->time);
    else if (k->played[0]) snprintf(t, sizeof(t), "Last played %s", k->played);
    else if (!k->was_played && !k->saved && !k->block) snprintf(t, sizeof(t), "Not played yet");
    add(s, sizeof(s), t);
    if (k->block) kb_sentence(why, sizeof(why), k->block);
    else if (games_has_spot(rom)) { kb_sentence(why, sizeof(why), k->sticker); add(s, sizeof(s), why); why[0] = '\0'; }
    int sw = font_measure(f, s, sx, FONT_MEDIUM), ww = why[0] ? font_measure(f, why, sx, FONT_SEMIBOLD) + (s[0] ? 20 : 0) : 0;
    if (sw > 960 - ww) sw = 960 - ww;
    x = (SCREEN_W - sw - ww) / 2;
    cy += 38;
    font_draw_ellipsis(f, r, s, x, kb_ty(cy, sx), sw + 2, sx, FONT_MEDIUM, th->muted);
    if (ww) font_draw_right(f, r, why, x + sw + ww, kb_ty(cy, sx), sx, FONT_SEMIBOLD, th->play);
}

/* All games as one line, a piece for every letter. */
static void line(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const wall_ref_t *refs, int n, int sel, float pos) {
    struct { int at, n, b; } run[RUNS];
    int nr = 0, cur = 0, y = 654, px = 16, last = -100;
    for (int i = 0; i < n && nr <= RUNS; ++i) {
        int b = games_letters_bucket(&refs[i]);
        if (nr && nr <= RUNS && run[nr - 1].b == b) { ++run[nr - 1].n; continue; }
        if (nr < RUNS) { run[nr].at = i; run[nr].n = 1; run[nr].b = b; }
        ++nr;
    }
    float u = 960.0f / (float)n;
    if (nr > RUNS) { run[0].at = 0; run[0].n = n; run[0].b = -1; nr = 1; }   /* not in the order of the letters */
    for (int i = 0; i < nr; ++i) if (sel >= run[i].at) cur = i;
    int ccx = 32 + (int)(((float)run[cur].at + (float)run[cur].n / 2) * u);
    for (int i = 0; i < nr; ++i) {
        int x = 32 + (int)((float)run[i].at * u + 0.5f), e = 32 + (int)((float)(run[i].at + run[i].n) * u + 0.5f), w = e - x - (nr > 1 ? 3 : 0);
        draw_rrect(r, x, y, w < 2 ? 2 : w, 8, w < 8 ? 1 : 4, i == cur && nr > 1 ? th->muted : th->control);
        if (run[i].b < 0) continue;
        char s[2] = {run[i].b == 0 || run[i].b == 27 ? '#' : (char)('A' + run[i].b - 1), 0};
        int cx = 32 + (int)(((float)run[i].at + (float)run[i].n / 2) * u);
        if (i != cur && (abs(cx - ccx) < 18 || cx - last < 18)) continue;   /* no room between its neighbours */
        font_draw_center(f, r, s, cx, kb_ty(y + 26, px), px, i == cur ? FONT_BOLD : FONT_SEMIBOLD, i == cur ? th->text : th->muted);
        last = cx;
    }
    draw_rrect(r, 32 + (int)((pos + 0.5f) * u) - 5, y - 8, 10, 24, 5, th->text);
}

/* ---- a frame ---- */

float games_big_near(SDL_Renderer *r, const theme_t *th, int tab, const wall_ref_t *refs, int n, int sel) {
    if (g_r != r) { memset(g_card, 0, sizeof(g_card)); g_r = r; }
    g_seen = SDL_GetTicks() | 1u;
    if (tab != g_tab || motion_level() || !g_pos.init) motion_set(&g_pos, (float)sel);
    else if (g_pos.to != (float)sel) {
        float at = motion_get(&g_pos);   /* from far away it comes in from the side, not past every game */
        if (fabsf(at - (float)sel) > 2.5f) motion_set(&g_pos, (float)sel + (at < (float)sel ? -1.0f : 1.0f));
        motion_to(&g_pos, (float)sel, SLIDE_MS);
    }
    g_tab = tab;
    float pos = motion_get(&g_pos);
    bake_t b;
    if (job1_take(&W, &b)) { if (find(b.key)) drop(&b); else put(r, &b); }
    for (int pass = 0; pass < 2; ++pass)   /* mark all that are near, then ask, the middle one first */
        for (int i = 0; i < KEEP; ++i) {
            int at = sel + (i & 1 ? (i + 1) / 2 : -i / 2);
            if (at < 0 || at >= n) continue;
            const game_rom_t *rom = games_wall_rom(&refs[at]);
            card_t *c = pass ? NULL : find(key_of(rom));
            if (c) c->used = ++g_tick;
            if (pass) want(r, th, rom);
        }
    return pos;
}

int games_big_card(const game_rom_t *rom, SDL_Texture **t, int *w, int *h) {
    const card_t *c = find(key_of(rom));
    size_of(rom, w, h);
    *t = c ? c->t : NULL;
    return c != NULL;
}

void games_big_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab, const wall_ref_t *refs, int n, int sel, int rest) {
    float pos = games_big_near(r, th, tab, refs, n, sel);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);   /* no wallpaper behind the covers */
    SDL_SetRenderDrawColor(r, th->bg.r, th->bg.g, th->bg.b, 255);
    SDL_RenderFillRect(r, NULL);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    games_wall_chips(r, f, th, tab);

    int c0 = (int)floorf(pos), w, h, w1;
    if (c0 < 0) c0 = 0;
    if (c0 > n - 1) c0 = n - 1;
    size_of(games_wall_rom(&refs[c0]), &w, &h);
    float x0 = SCREEN_W / 2.0f;
    if (c0 + 1 < n) { size_of(games_wall_rom(&refs[c0 + 1]), &w1, &h); x0 -= (pos - (float)c0) * ((float)(w + w1) / 2 + GAP); }
    for (int dir = 1; dir >= -1; dir -= 2) {
        float x = x0;
        int pw = w;
        for (int i = c0; i >= 0 && i < n && abs(i - c0) <= SIDE; i += dir) {
            const game_rom_t *rom = games_wall_rom(&refs[i]);
            size_of(rom, &w1, &h);
            if (i != c0) x += (float)dir * ((float)(pw + w1) / 2 + GAP);
            pw = w1;
            if (i != c0 || dir > 0) draw_cover(r, f, th, rom, (int)floorf(x + 0.5f), fabsf((float)i - pos));
        }
    }
    const game_rom_t *rom = games_wall_rom(&refs[sel]);
    size_of(rom, &w, &h);
    int side = w > h ? w : h;   /* where the cover steps forward from when the game opens */
    games_hero_stands(rom->path, (SDL_Rect){(SCREEN_W - side) / 2, TOP + BH - h / 2 - side / 2, side, side});
    caption(r, f, th, rom, games_wall_tab_con(tab) < 0, rest);
    line(r, f, th, refs, n, sel, pos);
}
