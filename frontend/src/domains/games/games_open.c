/* SPDX-License-Identifier: AGPL-3.0-only */
/* The opening of a game, from A to its first picture, and leaving it, the same backwards (games_open.h). */
#include "domains/games/games_open.h"
#include "core/busy.h"
#include "core/dev_mode.h"
#include "core/draw.h"
#include "core/fun.h"
#include "core/motion.h"
#include "core/still.h"
#include "core/ui.h"
#include "domains/games/games_browse.h"
#include "domains/games/games_hero.h"
#include "domains/games/games_reel.h"
#include "domains/games/games_shot.h"
#include "domains/games/games_state.h"
#include "domains/games/games_wall.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IN_MS    240   /* the cover steps forward */
#define OUT_MS   200   /* the game fades in */
#define DOTS_MS  450   /* waiting this long after that: the dots come */
#define BLIND_MS 10000  /* a game that stays black: show the black it has */
#define SIDE     380   /* the cover's box */
#define RAD      24
#define BOX_Y    154
#define DOTS_Y   692

enum { OFF = 0, IN, STANDS, WAITS, OUT };   /* STANDS: drawn, the load may begin; WAITS: for the game's first picture */
static struct {
    int        phase, moved;     /* moved: it had a place on the page to come from */
    int        started, asked;   /* t0 is set; games_open_due() said so */
    Uint32     t0, stood, loaded, out;
    SDL_Rect   from;
    SDL_Texture *pic;            /* a picture of the game grows instead of the cover */
    game_rom_t rom;
} O;
static SDL_Texture *g_icon;      /* a game without a cover: its system's picture */
static SDL_Renderer *g_r;

#define DARK games_reel_ground()   /* the new look: its own background, light or dark */

static void icon_free(void) { if (g_icon) SDL_DestroyTexture(g_icon); g_icon = NULL; }

void games_open_free(void) { icon_free(); still_free(); memset(&O, 0, sizeof(O)); }

int games_open_active(void) { return O.phase != OFF; }
int games_open_fades(void) { return O.phase == OUT; }

void games_open_start(app_ctx_t *ctx, const game_rom_t *rom) {
    icon_free();
    memset(&O, 0, sizeof(O));
    O.phase = IN;
    O.rom = *rom;
    O.moved = games_hero_at(rom->path, &O.from) && motion_level() == 0;
    still_want();
    shell_set_fullscreen(ctx, 1);
    motion_poke();
}

void games_open_from(SDL_Texture *pic, SDL_Rect at) {
    O.pic = pic;
    O.from = at;
    O.moved = motion_level() == 0;
}

void games_open_stop(app_ctx_t *ctx) {
    if (O.phase == OFF) return;
    busy_end();
    games_open_free();
    shell_set_fullscreen(ctx, 0);
}

int games_open_due(void) {
    if (O.phase != STANDS || O.asked) return 0;
    return O.asked = 1;
}

void games_open_load_begin(void) { if (O.phase == STANDS) busy_begin(SCREEN_W / 2, DOTS_Y, O.stood + DOTS_MS, DARK, ui_dots() ? theme_console(0)->text : (SDL_Color){241, 239, 245, 255}); }

void games_open_load_end(void) {
    busy_end();
    still_want();   /* the screen as it stands is what fades out over the game */
    if (O.phase == STANDS) { O.phase = WAITS; O.loaded = SDL_GetTicks(); motion_poke(); }
}

/* Where the game was left, k = 0 on its card, 1 over the whole screen. */
static void grown(SDL_Renderer *r, float k, Uint8 a) {
    SDL_Rect d = {(int)(O.from.x * (1 - k) + 0.5f), (int)(O.from.y * (1 - k) + 0.5f),
                  (int)(O.from.w + (SCREEN_W - O.from.w) * k + 0.5f), (int)(O.from.h + (SCREEN_H - O.from.h) * k + 0.5f)};
    SDL_SetTextureBlendMode(O.pic, a < 255 ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
    SDL_SetTextureAlphaMod(O.pic, a);
    SDL_RenderCopy(r, O.pic, NULL, &d);
    SDL_SetTextureAlphaMod(O.pic, 255);
    if (k < 1 && a == 255) games_reel_corners(r, d);
}

/* Its picture, k = 0 on its place on the page, 1 in the middle; grown by g about its centre. */
static void picture(SDL_Renderer *r, const theme_t *th, float k, float g, Uint8 a) {
    if (O.pic) { grown(r, k, a); return; }
    const SDL_Rect to = {(SCREEN_W - SIDE) / 2, BOX_Y, SIDE, SIDE};
    int w = SIDE, h = SIDE;
    SDL_Texture *t = games_hero_big(r, &O.rom, to, RAD, &w, &h);
    if (!t) {   /* no cover (or not read yet): the system's picture, baked once */
        fun_target_t sv;
        if (!g_icon && (g_icon = fun_target_begin(r, SIDE, SIDE, (SDL_Color){DARK.r, DARK.g, DARK.b, 0}, &sv)) != NULL) {
            games_hero_icon(r, th, &O.rom, (SDL_Rect){0, 0, SIDE, SIDE}, 264);
            fun_target_end(r, &sv);
        }
        t = g_icon;
        w = h = SIDE;
        if (!t) return;
    }
    float fw = (float)O.from.w / SIDE, fh = (float)O.from.h / SIDE, s = (1 + ((fw < fh ? fw : fh) - 1) * (1 - k)) * g;
    float cx = O.from.x + O.from.w / 2.0f, cy = O.from.y + O.from.h / 2.0f;
    cx += (SCREEN_W / 2.0f - cx) * k; cy += (BOX_Y + SIDE / 2.0f - cy) * k;
    SDL_Rect d = {0, 0, (int)(w * s + 0.5f), (int)(h * s + 0.5f)};
    d.x = (int)(cx - d.w / 2.0f + 0.5f); d.y = (int)(cy - d.h / 2.0f + 0.5f);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
#endif
    SDL_SetTextureAlphaMod(t, a);
    SDL_RenderCopy(r, t, NULL, &d);
    SDL_SetTextureAlphaMod(t, 255);
}

static void line(SDL_Renderer *r, font_ctx_t *f, const char *s, int cy, int px, int style, SDL_Color c, Uint8 a) {
    int w = font_measure(f, s, px, style), max = SCREEN_W - 128;
    c.a = a;
    if (a) font_draw_ellipsis(f, r, s, (SCREEN_W - (w < max ? w : max)) / 2, cy - px * 5 / 8, max, px, style, c);
}

static void words(app_ctx_t *ctx, SDL_Renderer *r, Uint8 a) {
    if (O.pic) return;
    const theme_t *th = app_theme(ctx);
    line(r, app_font(ctx), O.rom.title, 590, ui_px(34), FONT_BOLD, th->text, a);
    line(r, app_font(ctx), games_wall_label(O.rom.con), 632, ui_px(22), FONT_SEMIBOLD, th->muted, a);
}

/* The whole screen dark, not blended: four times as fast. */
static void ground(SDL_Renderer *r) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, DARK.r, DARK.g, DARK.b, 255);
    SDL_RenderFillRect(r, NULL);
}

/* Moments for pictures of a headless run: $POCKETOS_OPEN_AT ms after A, held there. */
static int held(void) { const char *e = dev_snapshot_active() ? getenv("POCKETOS_OPEN_AT") : NULL; return e ? atoi(e) : -1; }

void games_open_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (O.phase == OFF) return;
    if (g_r != r) { g_icon = NULL; g_r = r; }
    Uint32 now = SDL_GetTicks(), len = motion_level() == 0 ? IN_MS : motion_level() == 1 ? IN_MS / 2 : 0;
    int hold = held();
    if (!O.started) {   /* the first frame reads the picture: the clock starts after it */
        int w, h;
        if (!O.pic) games_hero_big(r, &O.rom, (SDL_Rect){(SCREEN_W - SIDE) / 2, BOX_Y, SIDE, SIDE}, RAD, &w, &h);
        O.t0 = now = SDL_GetTicks();
        O.started = 1;
    }
    Uint32 at = hold >= 0 ? (Uint32)hold : dev_snapshot_active() ? IN_MS : now - O.t0;
    if (O.phase != IN || at > len) at = len;
    float t = len ? (float)at / len : 1.0f, k = motion_ease(t), n = (t - 0.6f) / 0.4f;
    SDL_Texture *was = k < 1 ? still_tex(r) : NULL;
    ground(r);
    if (was) still_draw(r, (Uint8)(255 * (1 - k) + 0.5f));
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    picture(r, app_theme(ctx), O.moved ? k : 1.0f, 1.0f, O.moved ? 255 : (Uint8)(255 * k + 0.5f));
    words(ctx, r, n <= 0 ? 0 : n >= 1 ? 255 : (Uint8)(255 * n));
    if (O.phase == IN && at == len && hold < 0) {   /* this frame shows it complete */
        O.phase = STANDS;
        O.stood = now;
    } else if (O.phase >= STANDS && now - O.stood > DOTS_MS) busy_draw(r, SCREEN_W / 2, DOTS_Y, now - O.stood - DOTS_MS, DARK, app_theme(ctx)->text);
    motion_poke();
}

void games_open_over(app_ctx_t *ctx, SDL_Renderer *r, int seen) {
    Uint32 now = SDL_GetTicks(), len = motion_level() == 2 || dev_snapshot_active() ? 0 : OUT_MS;
    if (O.phase == WAITS && !seen && now - O.loaded < BLIND_MS) { games_open_render(ctx, r); return; }
    if (O.phase == WAITS) { O.phase = OUT; O.out = now; }
    if (O.phase != OUT) return;
    float o = len ? (float)(now - O.out) / len : 1.0f;
    if (o >= 1) { games_open_free(); motion_poke(); return; }
    Uint8 a = (Uint8)(255 * (1 - o) + 0.5f);
    motion_poke();
    if (still_draw(r, a)) return;   /* one plain blend, no pictures or words again */
    SDL_Color d = DARK;
    d.a = a;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    if (!O.pic) draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, d);
    picture(r, app_theme(ctx), 1.0f, 1.0f, a);
    words(ctx, r, a);
}

/* ---- leaving ---- */

#define PAGE_MS 700    /* longest wait for the cards beside it, or for the picture of the spot */
#define LOST_MS 1500   /* nothing is drawn (another screen, screen off): do not wait for it */

enum { L_OFF = 0, L_COVER, L_STANDS, L_BACK };   /* the game goes behind its cover; it is closed; the page comes up */
static struct { int phase, card, started; Uint32 t0, asked, page; SDL_Texture *screen; } V;   /* O has the picture and its place */

/* For pictures of a headless run: $POCKETOS_LEAVE_AT ms after the start, from 1000 on: after the page is there. */
static int leave_held(void) { const char *e = dev_snapshot_active() ? getenv("POCKETOS_LEAVE_AT") : NULL; return e ? atoi(e) : -1; }

void games_leave_free(void) {
    if (V.phase == L_OFF) return;
    if (V.screen) SDL_DestroyTexture(V.screen);
    memset(&V, 0, sizeof(V));
    games_open_free();
}

int games_leave_active(void) { return V.phase != L_OFF; }
int games_leave_backs(void) { return V.phase == L_BACK; }
int games_leave_due(void) { return V.phase == L_STANDS || (V.phase == L_COVER && leave_held() < 0 && SDL_GetTicks() - V.asked > LOST_MS); }

int games_leave_start(const game_rom_t *rom, const SDL_Rect *card) {
    games_leave_free();
    games_open_free();
    if (motion_level() == 2 || (dev_snapshot_active() && leave_held() < 0)) return 0;
    V.phase = L_COVER;
    V.asked = SDL_GetTicks();
    O.rom = *rom;
    if (card && motion_level() == 0) { V.card = 1; O.from = *card; }
    motion_poke();
    return 1;
}

/* How far this part is, 0 to 1; its first frame reads pictures, so the clock starts after it. */
static float part(int len, int from) {
    Uint32 now = SDL_GetTicks();
    if (!V.started) { V.started = 1; V.t0 = now; }
    int hold = leave_held(), at = hold >= 0 ? hold - from : (int)(now - V.t0);
    if (motion_level()) len /= 2;
    motion_poke();
    return at >= len ? 1 : at < 0 ? 0 : (float)at / (float)len;
}

void games_leave_render(app_ctx_t *ctx, SDL_Renderer *r) {
    int w, h;
    if (g_r != r) { g_icon = NULL; g_r = r; }
    if (!V.started) {
        V.screen = games_shot_texture(r);
        if (V.card) O.pic = V.screen;
        else {
            if (V.screen) { SDL_RenderCopy(r, V.screen, NULL, NULL); still_now(r); }
            games_hero_big(r, &O.rom, (SDL_Rect){(SCREEN_W - SIDE) / 2, BOX_Y, SIDE, SIDE}, RAD, &w, &h);
        }
    }
    float p = part(V.card ? IN_MS : OUT_MS, 0);
    ground(r);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    picture(r, app_theme(ctx), O.pic ? 1 - motion_ease(p) : 1, 1, 255);
    words(ctx, r, 255);
    if (!O.pic && p < 1) still_draw(r, (Uint8)(255 * (1 - p) + 0.5f));
    if (p >= 1) V.phase = L_STANDS;
}

void games_leave_page(app_ctx_t *ctx, SDL_Renderer *r) {
    if (V.phase != L_STANDS) return;
    if (!V.page) V.page = SDL_GetTicks() | 1u;
    if (V.screen && V.card) O.pic = games_reel_left(r, &O.rom, V.screen);   /* takes the screen, gives the card made of it */
    if (V.card) V.screen = NULL;
    int there = (V.card ? games_reel_ready() : !games_state_busy()) || SDL_GetTicks() - V.page > PAGE_MS;
    if (there) still_now(r);
    if (!V.card) {
        int pic = 0;
        O.moved = (games_hero_at(O.rom.path, &O.from) || (games_browse_full() && games_reel_card(&O.rom, &O.from, &pic) && !pic)) && motion_level() == 0;
    }
    ground(r);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    if (O.pic || !V.card) picture(r, app_theme(ctx), O.pic ? 0 : 1, 1, 255);
    if (!V.card) words(ctx, r, 255);
    motion_poke();
    if (there) { V.phase = L_BACK; V.started = 0; }
}

int games_leave_back(app_ctx_t *ctx, SDL_Renderer *r) {
    float p = part(IN_MS, 1000), k = 1 - motion_ease(p), n = (k - 0.6f) / 0.4f;
    ground(r);
    still_draw(r, (Uint8)(255 * (1 - k) + 0.5f));
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    if (O.pic) picture(r, app_theme(ctx), 0, 1, 255);
    else if (!V.card && p < 1) {
        picture(r, app_theme(ctx), O.moved ? k : 1, 1, O.moved ? 255 : (Uint8)(255 * k + 0.5f));
        words(ctx, r, n <= 0 ? 0 : (Uint8)(255 * n));
    }
    if (p < 1) return 0;
    games_leave_free();
    return 1;
}
