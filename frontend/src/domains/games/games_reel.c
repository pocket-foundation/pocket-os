/* SPDX-License-Identifier: AGPL-3.0-only */
/* The reel of games played last: its cards, how they move and are drawn (games_reel.h). */
#include "domains/games/games_reel.h"
#include "core/dev_mode.h"
#include "core/dots.h"
#include "core/draw.h"
#include "core/fun.h"
#include "core/job1.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_cover_job.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_hero.h"
#include "domains/games/games_look.h"
#include "domains/games/games_saves.h"
#include "domains/games/games_shot.h"
#include "domains/games/games_state.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CW   784
#define CH   588
#define CX   ((SCREEN_W - CW) / 2)
#define CY   28
#define GAP  22
#define RAD  26
#define ART  424          /* the box of a cover on a card */
#define SLIDE_MS 220
#define BACK_MS  260      /* the game's screen steps back into its card */
#define ENTER_MS 250      /* longest wait for the middle card before it slides in */
#define KEEP 5            /* the middle, two on each side */

/* The new look: a smaller card, the ones beside it half as large, the words on a tile of their own (games_reel_dots.c). */
static const SDL_Rect DOTS_AT = {152, 6, 720, 540};
#define ART_W (CW - 30)
#define ART_H (CH - 30)

SDL_Color games_reel_ground(void) { return ui_dots() ? theme_console(0)->bg : (SDL_Color){8, 9, 12, 255}; }
SDL_Rect games_reel_place(void) { return ui_dots() ? DOTS_AT : (SDL_Rect){CX, CY, CW, CH}; }

/* ---- cards ---- */

enum { HAS_NONE = 0, HAS_COVER, HAS_PIC };
typedef struct {
    Uint32    key;
    char      shot[800], cover[640];   /* "" = not to be used */
    uint32_t  ground;                  /* a card without a picture */
    uint32_t *px;                      /* CW x CH ARGB */
    int       has, big, w, h;          /* big: the cover may fill the card; w, h: its size there */
} bake_t;
typedef struct { Uint32 key, used; SDL_Texture *t; int has, w, h; } card_t;

static card_t        g_card[KEEP];
static SDL_Renderer *g_r;
static SDL_Texture  *g_corner;
static Uint32        g_tick, g_seen, g_live_key;
static motion_t      g_pos;
static motion_t      g_back;    /* 0 = the game's screen as it was, 1 = it is the middle card */
static SDL_Texture  *g_full;    /* that screen, while it steps back */
static Uint32        g_enter;   /* it opens: the cards stand still until the middle one is there, since then */
static struct { char path[sizeof(((game_rom_t *)0)->path)]; Uint32 key; } g_mid;   /* the middle card of the last frame */
static struct { char path[sizeof(((game_rom_t *)0)->path)]; Uint32 key, was; } g_left;   /* games_reel_left(); was: what its card was called then */

static void put_cover(bake_t *b) {
    cover_art_t a;
    cover_job_decode(b->cover, &a);
    int ok = a.px != NULL, iw = a.iw, ih = a.ih;
    free(a.px);
    if (!ok || iw < 1 || ih < 1) return;
    float s = (float)ART / (float)(iw > ih ? iw : ih), sw = (float)ART_W / (float)iw, sh_ = (float)ART_H / (float)ih;
    if (b->big) s = sw < sh_ ? sw : sh_;
    int w = (int)((float)iw * s + 0.5f), h = (int)((float)ih * s + 0.5f);
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    uint32_t *c = cover_job_sharp_decode(b->cover, w, h);
    if (!c) return;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32_t p = c[(size_t)y * (size_t)w + (size_t)x], *d = &b->px[(size_t)((CH - h) / 2 + y) * CW + (size_t)((CW - w) / 2 + x)], o = 0xFF000000u;
            uint32_t k = (uint32_t)((float)(p >> 24) * glook_cov(x, y, w, h, 20) + 0.5f);
            for (int sh = 0; sh < 24; sh += 8) o |= ((p >> sh & 255) * k + (*d >> sh & 255) * (255 - k) + 127) / 255 << sh;
            *d = o;
        }
    free(c);
    b->has = HAS_COVER; b->w = w; b->h = h;
}

static void bake(void *job) {
    bake_t *b = job;
    shot_t s;
    int small;
    b->has = HAS_NONE;
    b->px = malloc((size_t)CW * CH * 4);
    if (!b->px) return;
    if (b->shot[0] && games_shot_read(b->shot, &s, &small)) {
        games_shot_fit(&s, b->px, CW, CH, !small);
        games_shot_free(&s);
        b->has = HAS_PIC;
        return;
    }
    for (size_t i = 0; i < (size_t)CW * CH; ++i) b->px[i] = b->ground;
    if (b->cover[0]) put_cover(b);
}

static void drop(void *job) { bake_t *b = job; free(b->px); b->px = NULL; }
static job1_t W = {.name = "reel", .stack = 1 << 20, .size = sizeof(bake_t), .run = bake, .drop = drop};

void games_reel_free(void) {
    for (int i = 0; i < KEEP; ++i) if (g_card[i].t) SDL_DestroyTexture(g_card[i].t);
    memset(g_card, 0, sizeof(g_card));
    if (g_corner) SDL_DestroyTexture(g_corner);
    if (g_full) SDL_DestroyTexture(g_full);
    g_full = NULL;
    g_corner = NULL;
    g_mid.path[0] = '\0';
    g_seen = g_left.key = 0;
}

static int g_ready;   /* the last frame had the middle card and the ones beside it */
int games_reel_ready(void) { return g_ready; }
void games_reel_shutdown(void) { job1_stop(&W); games_reel_free(); }
void games_reel_tick(void) { if (g_seen && SDL_GetTicks() - g_seen > 3000) games_reel_free(); }

static Uint32 key_of(const game_rom_t *rom) { return glook_hash(rom->path, (Uint32)games_saved_at(rom) * 31u + (Uint32)games_has_spot(rom) + 7u) | 1u; }

static card_t *find(Uint32 key) {
    for (int i = 0; i < KEEP; ++i) if (g_card[i].t && g_card[i].key == key) return &g_card[i];
    return NULL;
}

/* The card of a game that is not running: its own, or how it was left a moment ago. */
static card_t *card_of(const game_rom_t *rom) {
    Uint32 key = key_of(rom);
    card_t *left = g_left.key && !strcmp(rom->path, g_left.path) ? find(g_left.key) : NULL, *c = left && key == g_left.was ? NULL : find(key);
    return c ? c : left;
}

/* A finished card becomes a texture in the place used longest ago; frees px. */
static void put(SDL_Renderer *r, const theme_t *th, const game_rom_t *rom, bake_t *b) {
    if (!b->px) return;
    card_t *c = &g_card[0];
    for (int i = 1; i < KEEP; ++i) if (g_card[i].used < c->used) c = &g_card[i];
    if (c->t) SDL_DestroyTexture(c->t);
    fun_target_t sv;
    memset(c, 0, sizeof(*c));
    if (b->has == HAS_NONE && rom) {   /* its system's picture is drawn by the UI thread */
        SDL_Color g = {(Uint8)(b->ground >> 16), (Uint8)(b->ground >> 8), (Uint8)b->ground, 255};
        if ((c->t = fun_target_begin(r, CW, CH, g, &sv)) != NULL) {
            games_hero_icon(r, th, rom, (SDL_Rect){0, 0, CW, CH}, 264);
            fun_target_end(r, &sv);
        }
    }
    if (!c->t && (c->t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, CW, CH)) != NULL) SDL_UpdateTexture(c->t, NULL, b->px, CW * 4);
    free(b->px);
    b->px = NULL;
    if (!c->t) return;
    SDL_SetTextureBlendMode(c->t, SDL_BLENDMODE_NONE);
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(c->t, SDL_ScaleModeLinear);
#endif
    c->key = b->key; c->has = b->has; c->w = b->w; c->h = b->h; c->used = ++g_tick;
}

/* Until the screen of the game stands as its card: nothing else is loaded meanwhile, it would jerk. */
static int moving(void) { return g_back.to < 1 || motion_running(&g_back); }

/* The running game's whole screen, bezel and look too, for the step back... */
static void take_screen(SDL_Renderer *r) { g_full = games_shot_texture(r); }

/* ...and once it stands, as its card: what was seen moved, and nothing changes. */
static void screen_card(SDL_Renderer *r, bake_t *b) {
    SDL_Texture *was = SDL_GetRenderTarget(r);
    uint32_t *px = malloc((size_t)SCREEN_W * SCREEN_H * 4);
    int ok = px && SDL_SetRenderTarget(r, g_full) == 0 && SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, px, SCREEN_W * 4) == 0;
    SDL_SetRenderTarget(r, was);
    if (ok && (b->px = malloc((size_t)CW * CH * 4)) != NULL) { games_shot_shrink(px, SCREEN_W, SCREEN_H, b->px, CW, CH); b->has = HAS_PIC; }
    free(px);
    SDL_DestroyTexture(g_full);
    g_full = NULL;
}

static void want(SDL_Renderer *r, const theme_t *th, const game_rom_t *rom, int live) {
    Uint32 key = live ? g_live_key : key_of(rom);
    card_t *c = find(key);
    if (!live && !c && (c = card_of(rom)) != NULL && key != g_left.was) c = NULL;   /* saved since: its new picture */
    if (c) { c->used = ++g_tick; return; }
    bake_t b;
    memset(&b, 0, sizeof(b));
    b.key = key;
    if (live) {   /* the running game: as it stands now */
        if (!g_full) take_screen(r);
        if (g_full && moving()) return;
        if (g_full) screen_card(r, &b);
        if (b.px) { put(r, th, rom, &b); return; }
    }
    if (!dev_snapshot_active() && !job1_idle(&W)) return;
    SDL_Color g = ui_dots() ? th->surface_2 : games_hero_card(th, glook_fam(rom->con));
    b.big = ui_dots();
    b.ground = 0xFF000000u | (uint32_t)g.r << 16 | (uint32_t)g.g << 8 | g.b;
    if (games_has_spot(rom)) games_saves_thumb_path(rom, b.shot, sizeof(b.shot));
    if (b.shot[0] && games_state_writes(b.shot)) { motion_poke(); return; }   /* it comes after its state: not the older one, nor none */
    if (!games_cover_file(rom, b.cover, sizeof(b.cover))) b.cover[0] = '\0';
    if (dev_snapshot_active()) { bake(&b); put(r, th, rom, &b); }
    else job1_submit(&W, &b);
}

SDL_Texture *games_reel_left(SDL_Renderer *r, const game_rom_t *rom, SDL_Texture *screen) {
    bake_t b;
    memset(&b, 0, sizeof(b));
    if (g_full) SDL_DestroyTexture(g_full);
    g_full = screen;
    screen_card(r, &b);
    b.key = g_left.key = (SDL_GetTicks() << 1) | 1u;
    snprintf(g_left.path, sizeof(g_left.path), "%s", rom->path);
    g_left.was = key_of(rom);
    put(r, NULL, NULL, &b);
    card_t *c = find(g_left.key);
    return c ? c->t : NULL;
}

void games_reel_corners(SDL_Renderer *r, SDL_Rect c) {
    if (ui_dots()) { dots_round(r, c, 20, games_reel_ground()); return; }
    SDL_Color g = games_reel_ground();
    if (!g_corner) {
        uint32_t px[4 * RAD * RAD];
        for (int y = 0; y < 2 * RAD; ++y)
            for (int x = 0; x < 2 * RAD; ++x)
                px[y * 2 * RAD + x] = (uint32_t)((1 - glook_cov(x, y, 2 * RAD, 2 * RAD, RAD)) * 255 + 0.5f) << 24 | (uint32_t)g.r << 16 |
                                      (uint32_t)g.g << 8 | g.b;
        g_corner = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 2 * RAD, 2 * RAD);
        if (!g_corner) return;
        SDL_UpdateTexture(g_corner, NULL, px, 2 * RAD * 4);
        SDL_SetTextureBlendMode(g_corner, SDL_BLENDMODE_BLEND);
    }
    for (int i = 0; i < 4; ++i) {
        SDL_Rect s = {(i & 1) * RAD, (i >> 1) * RAD, RAD, RAD}, d = {i & 1 ? c.x + c.w - RAD : c.x, i >> 1 ? c.y + c.h - RAD : c.y, RAD, RAD};
        SDL_RenderCopy(r, g_corner, &s, &d);
    }
}

SDL_Texture *games_reel_card(const game_rom_t *rom, SDL_Rect *at, int *pic) {
    card_t *c = strcmp(rom->path, g_mid.path) ? NULL : g_mid.key == g_live_key ? find(g_mid.key) : card_of(rom);
    *pic = 0;
    if (!c) return NULL;
    *pic = c->has == HAS_PIC;
    SDL_Rect p = games_reel_place();
    int side = ui_dots() ? (c->w > c->h ? c->w : c->h) * p.w / CW : ART;
    *at = *pic ? p : (SDL_Rect){p.x + (p.w - side) / 2, p.y + (p.h - side) / 2, side, side};
    return c->t;
}

/* ---- a frame ---- */

/* Pictures of a headless run: that much of the step back, in percent. */
static int held(void) { const char *e = dev_snapshot_active() ? getenv("POCKETOS_BACK_AT") : NULL; return e ? atoi(e) : -1; }

void games_reel_enter(int sel, int how) {
    int moves = motion_level() == 0 && !dev_snapshot_active();
    motion_set(&g_pos, moves && how == REEL_SLIDE ? (float)sel - 0.4f : (float)sel);
    motion_set(&g_back, how == REEL_STEP_BACK && (moves || held() >= 0) ? 0 : 1);
    if (g_full) SDL_DestroyTexture(g_full);
    g_full = NULL;
    g_enter = SDL_GetTicks() | 1u;
    g_mid.path[0] = '\0';
    g_live_key = (SDL_GetTicks() << 1) | 1u;   /* the running game's picture is taken anew */
}

/* back: 1 = as always; under 1 the camera is still nearer, at 0 the middle card fills the screen. */
static void draw_card(SDL_Renderer *r, const theme_t *th, const game_rom_t *rom, float d, int live, float back) {
    const SDL_Rect p = games_reel_place();
    int dots = ui_dots();
    float z = 1 + ((float)SCREEN_W / (float)p.w - 1) * (1 - back), my = SCREEN_H / 2.0f + ((float)p.y + (float)p.h / 2.0f - SCREEN_H / 2.0f) * back;
    float n = fabsf(d) < 1 ? fabsf(d) : 1, k = 1 - (dots ? 0.5f : 0.08f) * n, w = (float)p.w * k * z, h = (float)p.h * k * z;
    float step = dots ? 556 : CW + GAP - CW * 0.04f;
    SDL_Rect q = {(int)floorf(SCREEN_W / 2.0f + d * step * z - w / 2 + 0.5f), (int)floorf(my - h / 2 + 0.5f), (int)(w + 0.5f), (int)(h + 0.5f)};
    if (q.x >= SCREEN_W || q.x + q.w <= 0) return;
    card_t *c = live ? find(g_live_key) : card_of(rom);
    if (live && g_full) SDL_RenderCopy(r, g_full, NULL, &q);
    else if (c) SDL_RenderCopy(r, c->t, NULL, &q);
    else draw_rect(r, q.x, q.y, q.w, q.h, th->surface);   /* on its way */
    if (n > 0.01f) {
        SDL_Color v = games_reel_ground();
        v.a = (Uint8)((float)(!dots ? 140 : ui_light() ? 51 : 97) * n + 0.5f);
        draw_rect(r, q.x, q.y, q.w, q.h, v);
    }
    if (back > 0) games_reel_corners(r, q);
}

/* Title, system and when, the buttons and which one it is. */
static void words(app_ctx_t *ctx, SDL_Renderer *r, const game_rom_t *rom, int now, float a, int sel, int n, const char *hint) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int tpx = ui_px(32), spx = ui_px(20), cy = 652;
    if (a > 0) {   /* covered before */
        SDL_Color tx = th->text, mu = th->muted, wc = now ? th->esc : games_block(rom) ? th->play : th->muted;
        tx.a = mu.a = wc.a = (Uint8)(255 * a + 0.5f);
        char when[48];
        if (now) snprintf(when, sizeof(when), "Playing now");
        else if (games_block(rom)) kb_sentence(when, sizeof(when), games_block(rom));
        else games_when_text(rom, when, sizeof(when));
        int ww = when[0] ? font_measure(f, when, spx, FONT_SEMIBOLD) : 0, room = CW - ww - 24;
        const char *sys = games_wall_label(rom->con);
        int sw = font_measure(f, sys, spx, FONT_SEMIBOLD) + 16, tw = font_measure(f, rom->title, tpx, FONT_BOLD);
        if (tw + sw > room) { sys = games_lib_console(rom->con)->tag; sw = font_measure(f, sys, spx, FONT_SEMIBOLD) + 16; }
        if (tw > room - sw) tw = room - sw;
        font_draw_ellipsis(f, r, rom->title, CX, kb_ty(cy, tpx), tw + 2, tpx, FONT_BOLD, tx);
        font_draw(f, r, sys, CX + tw + 16, kb_ty(cy + 3, spx), spx, FONT_SEMIBOLD, mu);
        if (ww) font_draw_right(f, r, when, CX + CW, kb_ty(cy + 3, spx), spx, FONT_SEMIBOLD, wc);
    }
    char cnt[24];
    snprintf(cnt, sizeof(cnt), "%d / %d", sel + 1, n);
    int cw = font_measure(f, cnt, spx, FONT_SEMIBOLD);
    shell_draw_hints(ctx, r, CX, HINTS_Y, CX + CW - cw - 16, hint);
    font_draw_right(f, r, cnt, CX + CW, kb_ty(SCREEN_H - HINTBAR_H / 2, spx), spx, FONT_SEMIBOLD, th->muted);
}

void games_reel_draw(app_ctx_t *ctx, SDL_Renderer *r, const wall_ref_t *refs, int n, int sel, int live, const char *hint) {
    const theme_t *th = app_theme(ctx);
    if (g_r != r) { memset(g_card, 0, sizeof(g_card)); g_corner = g_full = NULL; g_r = r; }
    g_seen = SDL_GetTicks() | 1u;
    int still = g_enter && SDL_GetTicks() - g_enter < ENTER_MS && !(live == sel && g_full) && !(live == sel ? find(g_live_key) : card_of(games_wall_rom(&refs[sel])));
    if (still) motion_poke();   /* what this frame has to load would eat the slide: it starts with the next one */
    else if (g_pos.to != (float)sel || !g_pos.init) {
        if (motion_level() || !g_pos.init || fabsf(motion_get(&g_pos) - (float)sel) > 2.5f) motion_set(&g_pos, (float)sel);
        else motion_to(&g_pos, (float)sel, SLIDE_MS);
        g_enter = 0;
    }
    if (!still && g_back.to < 1 && held() < 0) motion_to(&g_back, 1, BACK_MS);
    float pos = motion_get(&g_pos), back = held() >= 0 && g_back.to < 1 ? (float)held() / 100 : motion_get(&g_back);
    bake_t b;
    if (job1_take(&W, &b)) {
        const game_rom_t *own = NULL;   /* still in the list? */
        for (int i = 0; i < n && !own; ++i) if (key_of(games_wall_rom(&refs[i])) == b.key) own = games_wall_rom(&refs[i]);
        if (own) put(r, th, own, &b); else drop(&b);
    }
    static const int order[KEEP] = {0, 1, -1, 2, -2};
    for (int i = KEEP - 1; i >= 0; --i) {   /* the middle one last: it is thrown out last, and asked for first below */
        card_t *c = sel + order[i] >= 0 && sel + order[i] < n ? (live == sel + order[i] ? find(g_live_key) : card_of(games_wall_rom(&refs[sel + order[i]]))) : NULL;
        if (c) c->used = ++g_tick;
    }
    for (int i = 0; i < KEEP; ++i) {
        int at = sel + order[i];
        if (at >= 0 && at < n && (i < 3 || !moving())) want(r, th, games_wall_rom(&refs[at]), live == at);
    }
    g_ready = 1;
    for (int i = 0; i < 3; ++i) {
        int at = sel + order[i];
        if (at >= 0 && at < n && live != at && !card_of(games_wall_rom(&refs[at]))) g_ready = 0;
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);   /* opaque: a blended fill takes four times as long */
    SDL_Color gc = games_reel_ground();
    SDL_SetRenderDrawColor(r, gc.r, gc.g, gc.b, 255);
    SDL_RenderFillRect(r, NULL);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    const game_rom_t *rom = games_wall_rom(&refs[sel]);
    int now = live == sel;
    snprintf(g_mid.path, sizeof(g_mid.path), "%s", rom->path);
    g_mid.key = now ? g_live_key : key_of(rom);
    float a = 1 - fabsf(pos - (float)sel) * 2.5f;
    if (ui_dots()) games_reel_words(ctx, r, rom, now, a > 0.5f && back > 0.5f, sel, n, hint);
    else words(ctx, r, rom, now, back > 0.5f ? a : 0, sel, n, hint);
    int at0 = (int)floorf(pos);
    if (ui_dots())   /* the middle one over the ones beside it */
        for (int i = at0 - 1; i <= at0 + 2; ++i) if (i >= 0 && i < n && i != sel) draw_card(r, th, games_wall_rom(&refs[i]), (float)i - pos, live == i, back);
    if (ui_dots()) draw_card(r, th, rom, (float)sel - pos, now, back);
    else for (int i = at0 + 2; i >= at0 - 1; --i)   /* last: a screen that steps back uncovers the words */
        if (i >= 0 && i < n) draw_card(r, th, games_wall_rom(&refs[i]), (float)i - pos, live == i, back);
    if (ui_dots() && now && back >= 1 && pos == (float)sel) games_reel_running(ctx, r, games_reel_place());
    if (back < 1 || g_full || !job1_idle(&W) || pos != (float)sel) motion_poke();
}
