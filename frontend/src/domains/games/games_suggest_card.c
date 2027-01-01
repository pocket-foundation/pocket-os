/* SPDX-License-Identifier: AGPL-3.0-only */
/* What is on a card of "What to play": baked once into plain pixels, then only moved (games_suggest.h). The worker reads
 * the cover and the picture of the saved spot, the UI thread draws paper, words and symbols around them. */
#include "domains/games/games_suggest_priv.h"
#include "core/dev_mode.h"
#include "core/dots.h"
#include "core/draw.h"
#include "core/fun.h"
#include "core/job1.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_cover_job.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_genre.h"
#include "domains/games/games_hero.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_saves.h"
#include "domains/games/games_shot.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEEP  12       /* the hand, those put away, and a new hand while the old one still goes together */
#define ART_W 368
#define ART_H 336
#define ART_CY (SC_H / 2 + SC_ART_DY)

static const SDL_Color PAPER = {0xE2, 0xD7, 0xBF, 255}, RIM = {0xBF, 0xB2, 0x94, 255}, MAT = {0xD5, 0xC9, 0xAE, 255},
                       INK = {0x2A, 0x24, 0x20, 255}, SOFT = {0x5F, 0x55, 0x46, 255}, RED = {0x7C, 0x2A, 0x24, 255}, MARK = {0x94, 0x39, 0x2F, 255};

typedef struct { unsigned key; char cover[640], shot[800]; uint32_t *art, *photo; int w, h; } bake_t;

static scard_t   g_card[KEEP];
static unsigned  g_tick;
static uint32_t *g_back, *g_blank;
static bake_t    g_got;          /* read, not drawn yet */
static int       g_got_asked;

static uint32_t argb(SDL_Color c) { return 0xFF000000u | (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b; }

static uint32_t *plain(int w, int h, SDL_Color c) {
    uint32_t *p = malloc((size_t)w * (size_t)h * 4);
    for (int i = 0; p && i < w * h; ++i) p[i] = argb(c);
    return p;
}

/* ---- the worker ---- */

static void bake(void *job) {
    bake_t *b = job;
    shot_t s;
    int small;
    if (b->cover[0]) b->art = cover_job_fit_decode(b->cover, &b->w, &b->h);
    if (!b->shot[0] || !games_shot_read(b->shot, &s, &small)) return;
    const int w = SC_PH_W - 18, h = SC_PH_H - 18;
    uint32_t *px = malloc((size_t)w * (size_t)h * 4);
    if (px && (b->photo = plain(SC_PH_W, SC_PH_H, (SDL_Color){0xEF, 0xE6, 0xD3, 255})) != NULL) {
        games_shot_fit(&s, px, w, h, !small);
        for (int y = 0; y < h; ++y) memcpy(b->photo + (y + 9) * SC_PH_W + 9, px + y * w, (size_t)w * 4);
    }
    free(px);
    games_shot_free(&s);
}

static void drop(void *job) { bake_t *b = job; free(b->art); free(b->photo); b->art = b->photo = NULL; b->key = 0; }
static job1_t W = {.name = "cards", .stack = 1 << 20, .size = sizeof(bake_t), .run = bake, .drop = drop};

/* ---- the UI thread's part ---- */

/* A finished picture of a target as plain pixels; the target goes. */
static uint32_t *pixels(SDL_Renderer *r, SDL_Texture *t, int w, int h) {
    uint32_t *p = t ? malloc((size_t)w * (size_t)h * 4) : NULL;
    SDL_Texture *was = SDL_GetRenderTarget(r);
    if (p && (SDL_SetRenderTarget(r, t) != 0 || SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, p, w * 4) != 0)) { free(p); p = NULL; }
    SDL_SetRenderTarget(r, was);
    if (t) SDL_DestroyTexture(t);
    return p;
}

#define LINES 3
/* Breaks t into lines of at most w; 0 = it needs more than max. */
static int breaks(font_ctx_t *f, const char *t, int px, int w, int max, char out[LINES][128]) {
    int n = 0;
    char cur[128] = "";
    for (const char *p = t; *p; ) {
        size_t l = strcspn(p, " ");
        char with[128];
        snprintf(with, sizeof(with), "%s%s%.*s", cur, cur[0] ? " " : "", (int)l, p);
        if (cur[0] && font_measure(f, with, px, FONT_BOLD) > w) {
            if (n + 1 >= max) return 0;
            snprintf(out[n++], 128, "%s", cur);
            snprintf(cur, sizeof(cur), "%.*s", (int)l, p);
        } else snprintf(cur, sizeof(cur), "%s", with);
        p += l;
        while (*p == ' ') ++p;
    }
    if (font_measure(f, cur, px, FONT_BOLD) > w) return 0;
    snprintf(out[n++], 128, "%s", cur);
    return n;
}

/* The name as large as it fits, in the middle, with a line of facts under it. */
static void name(SDL_Renderer *r, font_ctx_t *f, const char *title, const char *line, int y, int h, int w, SDL_Color ink, SDL_Color soft) {
    static const struct { int px, lh, max; } TRY[] = {{30, 36, 1}, {26, 30, 2}, {24, 28, 3}, {21, 25, 3}, {18, 22, 3}};
    char l[LINES][128];
    int n = 0, k = 0;
    for (; k < 5 && !n; ++k) n = breaks(f, title, TRY[k].px, w, TRY[k].max, l);
    --k;
    if (!n) { snprintf(l[0], 128, "%s", title); n = 1; }
    if (n == 2) {   /* two lines of about the same length */
        char even[LINES][128];
        for (int ww = w; ww > w / 3; ww -= 12) { if (breaks(f, title, TRY[k].px, ww, 2, even) != 2) break; memcpy(l, even, sizeof(l)); }
    }
    int th = n * TRY[k].lh + (line[0] ? 30 : 0), cy = y + (h - th) / 2 + TRY[k].lh / 2;
    for (int i = 0; i < n; ++i, cy += TRY[k].lh) {
        int tw = font_measure(f, l[i], TRY[k].px, FONT_BOLD);
        if (tw > w) tw = w;
        font_draw_ellipsis(f, r, l[i], SC_W / 2 - tw / 2, kb_ty(cy, TRY[k].px), tw + 2, TRY[k].px, FONT_BOLD, ink);
    }
    if (line[0]) font_draw_center(f, r, line, SC_W / 2, kb_ty(cy - TRY[k].lh / 2 + 17, 20), 20, FONT_MEDIUM, soft);
}

static uint32_t *face(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *p, const bake_t *b) {
    const game_rom_t *rom = games_wall_rom(&p->ref);
    font_ctx_t *f = app_font(ctx);
    fun_target_t sv;
    SDL_Texture *t = fun_target_begin(r, SC_W, SC_H, PAPER, &sv), *a = NULL;
    if (!t) return NULL;
    draw_rrect(r, 16, 54, SC_W - 32, 352, 14, MAT);
    if (b->art && (a = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, b->w, b->h)) != NULL) {
        SDL_UpdateTexture(a, NULL, b->art, b->w * 4);
        SDL_SetTextureBlendMode(a, SDL_BLENDMODE_BLEND);
        SDL_RenderCopy(r, a, NULL, &(SDL_Rect){(SC_W - b->w) / 2, ART_CY - b->h / 2, b->w, b->h});
        SDL_DestroyTexture(a);
    } else games_hero_icon(r, app_theme(ctx), rom, (SDL_Rect){28, ART_CY - ART_H / 2, ART_W, ART_H}, 264);
    font_draw_ellipsis(f, r, games_wall_label(rom->con), 24, kb_ty(30, 18), 320, 18, FONT_SEMIBOLD, SOFT);
    games_genre_symbol(r, p->genre, 30, SC_W - 54, 14, INK);
    char line[96];
    games_pick_line(p, line, sizeof(line));
    name(r, f, rom->title, line, 466, 136, SC_W - 40, INK, SOFT);
    draw_ring(r, 0, 0, SC_W, SC_H, SC_RAD, 2, RIM);
    fun_target_end(r, &sv);
    return pixels(r, t, SC_W, SC_H);
}

static uint32_t *label(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *p, int *w) {
    static const SDL_Color C[PICK_PILES][2] = {
        [PICK_LEFT] = {{0xE0, 0xB0, 0x00, 255}, {0x1A, 0x14, 0x00, 255}}, [PICK_FAV] = {{0xA9, 0x2F, 0x2B, 255}, {0xFB, 0xEE, 0xE9, 255}},
        [PICK_KIND] = {{0x2D, 0x58, 0xA6, 255}, {0xEE, 0xF2, 0xFB, 255}}, [PICK_CHANGE] = {{0x2C, 0x70, 0x38, 255}, {0xEC, 0xF6, 0xEC, 255}},
        [PICK_AGAIN] = {{0x5A, 0x53, 0x47, 255}, {0xF4, 0xEE, 0xE2, 255}}, [PICK_REST] = {{0x5A, 0x53, 0x47, 255}, {0xF4, 0xEE, 0xE2, 255}},
    };
    char why[96];
    font_ctx_t *f = app_font(ctx);
    fun_target_t sv;
    SDL_Color fg = C[p->pile][1];
    int px = 20, icon = p->pile != PICK_KIND && p->pile != PICK_CHANGE && p->why != WHY_ONLY, x = 26, tw;
    games_pick_why(p, why, sizeof(why));
    while ((tw = font_measure(f, why, px, FONT_SEMIBOLD)) > 330 && px > 16) --px;
    *w = tw + 44 + (icon ? 32 : 0);
    SDL_Texture *t = fun_target_begin(r, *w, SC_LB_H, C[p->pile][0], &sv);
    if (!t) return NULL;
    if (icon && p->pile == PICK_LEFT) sprite_glyph(r, GLYPH_PLAY, 24, x + 11, SC_LB_H / 2, fg);
    else if (icon) games_icon_draw(r, p->pile == PICK_FAV ? GICON_HEART : p->pile == PICK_AGAIN ? GICON_CLOCK : GICON_STAR, 22, x, SC_LB_H / 2 - 11, fg);
    font_draw(f, r, why, x + (icon ? 32 : 0), kb_ty(SC_LB_H / 2, px), px, FONT_SEMIBOLD, fg);
    fun_target_end(r, &sv);
    return pixels(r, t, *w, SC_LB_H);
}

/* The last card: a back with a plate on it. */
static uint32_t *last(app_ctx_t *ctx, SDL_Renderer *r, int none) {
    fun_target_t sv;
    const uint32_t *back = sc_back(r);
    SDL_Texture *t = back ? fun_target_begin(r, SC_W, SC_H, PAPER, &sv) : NULL, *a;
    if (!t) return NULL;
    if ((a = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, SC_W, SC_H)) != NULL) {
        SDL_UpdateTexture(a, NULL, back, SC_W * 4);
        SDL_RenderCopy(r, a, NULL, NULL);
        SDL_DestroyTexture(a);
    }
    draw_rrect(r, 52, 206, 320, 200, 20, PAPER);
    name(r, app_font(ctx), none ? "Nothing to suggest here" : "That's all of them", none == 1 ? "Every game is finished" : none ? "No game can be played yet" : "Left goes back", 206, 200, 280, INK, INK);
    fun_target_end(r, &sv);
    return pixels(r, t, SC_W, SC_H);
}

/* Our own back: the buttons of the handheld, scattered in rows. */
const uint32_t *sc_back(SDL_Renderer *r) {
    fun_target_t sv;
    if (g_back) return g_back;
    if (ui_dots()) return (g_back = pixels(r, sd_back(r), SD_W, SD_H)) ? g_back : sc_blank();
    SDL_Texture *t = fun_target_begin(r, SC_W, SC_H, PAPER, &sv);
    if (!t) return sc_blank();
    draw_rrect(r, 14, 14, SC_W - 28, SC_H - 28, 16, RED);
    SDL_Rect clip = {20, 20, SC_W - 40, SC_H - 40};
    SDL_RenderSetClipRect(r, &clip);
    for (int y = 0; y < 13; ++y)
        for (int x = 0; x < 9; ++x) {
            int cx = 20 + x * 48 + y % 2 * 24, cy = 20 + y * 48, k = (x * 2 + y * 3) % 4;
            if (k == 0) { draw_rrect(r, cx - 5, cy - 14, 10, 28, 2, MARK); draw_rrect(r, cx - 14, cy - 5, 28, 10, 2, MARK); }
            else if (k == 1) draw_disc(r, cx, cy, 18, MARK);
            else if (k == 2) draw_rrect(r, cx - 14, cy - 6, 28, 12, 6, MARK);
            else draw_tri(r, (float)cx, (float)cy - 12, (float)cx + 12, (float)cy + 9, (float)cx - 12, (float)cy + 9, MARK);
        }
    SDL_RenderSetClipRect(r, NULL);
    draw_ring(r, 0, 0, SC_W, SC_H, SC_RAD, 2, RIM);
    fun_target_end(r, &sv);
    g_back = pixels(r, t, SC_W, SC_H);
    return g_back ? g_back : sc_blank();
}

const uint32_t *sc_blank(void) { return g_blank ? g_blank : (g_blank = plain(SC_W, SC_H, ui_dots() ? DOTS_ON : PAPER)); }

/* ---- the cards that are kept ---- */

static void clear(scard_t *c) { free(c->face); free(c->label); free(c->photo); memset(c, 0, sizeof(*c)); }

scard_t *sc_find(const pick_t *p) {
    for (int i = 0; i < KEEP; ++i) if (g_card[i].key == p->key && g_card[i].face) { g_card[i].used = ++g_tick; return &g_card[i]; }
    return NULL;
}

void sc_forget(unsigned key) { for (int i = 0; i < KEEP; ++i) if (g_card[i].key == key) clear(&g_card[i]); }

static void put(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *p, bake_t *b) {
    scard_t *c = &g_card[0];
    for (int i = 1; i < KEEP; ++i) if (g_card[i].used < c->used) c = &g_card[i];
    clear(c);
    c->key = p->key; c->used = ++g_tick;
    c->w = ui_dots() ? SD_W : SC_W; c->h = ui_dots() ? SD_H : SC_H;
    if (ui_dots()) {
        if (b->art) { c->w = b->w; c->h = b->h; }
        c->face = p->ref.con < 0 ? pixels(r, sd_back(r), c->w, c->h) : NULL;
        if (!c->face) { SDL_Texture *t = sd_face(ctx, r, p, b->art, &c->w, &c->h); c->face = pixels(r, t, c->w, c->h); }
        c->photo = b->photo;
        b->photo = NULL;
        if (p->ref.con >= 0) { c->aw = c->w; c->ah = c->h; }   /* the last card is no game to launch */
    } else if (p->ref.con < 0) c->face = last(ctx, r, p->why);
    else {
        c->face = face(ctx, r, p, b);
        c->label = label(ctx, r, p, &c->lw);
        c->photo = b->photo;
        b->photo = NULL;
        c->aw = b->art ? b->w : 264; c->ah = b->art ? b->h : 264;
    }
    drop(b);
}

void sc_take(void) {
    bake_t b;
    if (g_got.key && !g_got_asked) drop(&g_got);   /* nobody waits for it any more */
    g_got_asked = 0;
    if (!job1_take(&W, &b)) return;
    drop(&g_got);
    g_got = b;
    g_got_asked = 1;
}

int sc_want(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *p, int now) {
    if (sc_find(p)) return 1;
    bake_t b;
    memset(&b, 0, sizeof(b));
    if (p->ref.con < 0) { if (now) put(ctx, r, p, &b); return now; }
    if (g_got.key == p->key) { g_got_asked = 1; if (now) put(ctx, r, p, &g_got); else motion_poke(); return now; }
    if (!dev_snapshot_active() && (!job1_idle(&W) || g_got.key)) return 0;
    const game_rom_t *rom = games_wall_rom(&p->ref);
    b.key = p->key;
    b.w = ui_dots() ? 360 : ART_W; b.h = ui_dots() ? 450 : ART_H;
    if (!games_cover_file(rom, b.cover, sizeof(b.cover))) b.cover[0] = '\0';
    if (p->spot) games_saves_thumb_path(rom, b.shot, sizeof(b.shot));
    if (dev_snapshot_active()) { bake(&b); put(ctx, r, p, &b); return 1; }
    job1_submit(&W, &b);
    return 0;
}

int  sc_busy(void) { return !job1_idle(&W) || g_got.key; }
void sc_free(void) {
    for (int i = 0; i < KEEP; ++i) clear(&g_card[i]);
    drop(&g_got);
    free(g_back); free(g_blank);
    g_back = g_blank = NULL;
}
void sc_stop(void) { job1_stop(&W); sc_free(); }
