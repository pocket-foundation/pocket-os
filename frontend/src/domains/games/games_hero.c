/* SPDX-License-Identifier: AGPL-3.0-only */
/* The focused game's cover at panel size (games_hero.h). */
#include "domains/games/games_hero.h"
#include "core/dev_mode.h"
#include "core/fun.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_cover_job.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_look.h"
#include "domains/games/games_spot.h"
#include "domains/games/games_sysart.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SHOW_NOTHING = 0, SHOW_ICON, SHOW_ART };   /* what the box holds */
enum { SOFT = 0, ASKED, SHARP };                  /* the cover: enlarged, sharp one on its way, sharp (or no better one) */

static struct {
    SDL_Texture *t;
    char     path[sizeof(((game_rom_t *)0)->path)];   /* whose cover t is */
    unsigned serial;                                  /* the decode it was made from */
    int      bw, bh, rad, w, h, opaque, step;
} H;
static SDL_Renderer *g_r;
static struct { char path[sizeof(H.path)]; SDL_Rect at; int on; } g_at;   /* what stands where on the page */
static int g_show, g_icon_con = -1, g_fam = FAM_GREY;

static void drop(void) {
    if (H.t) SDL_DestroyTexture(H.t);
    memset(&H, 0, sizeof(H));
}

void games_hero_free(void) {
    drop();
    g_r = NULL;
    g_show = SHOW_NOTHING;
}

/* w x h pixels with their corners cut become the picture; frees px. */
static int put(SDL_Renderer *r, uint32_t *px, int w, int h, int rad) {
    int opaque = 1;
    if (!px) return 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint32_t *p = &px[(size_t)y * w + x], a = *p >> 24;
            if (a < 255) opaque = 0;
            *p = (*p & 0xFFFFFFu) | (uint32_t)(a * glook_cov(x, y, w, h, rad) + 0.5f) << 24;
        }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) SDL_UpdateTexture(t, NULL, px, w * 4);
    free(px);
    if (!t) return 0;
    if (H.t) SDL_DestroyTexture(H.t);
    H.t = t; H.w = w; H.h = h; H.opaque = opaque;
    return 1;
}

/* The cached cover scaled to w x h, its own alpha kept. */
static uint32_t *enlarge(SDL_Renderer *r, const cover_look_t *c, int w, int h) {
    fun_target_t sv;
    SDL_Texture *t = fun_target_begin(r, w, h, (SDL_Color){0, 0, 0, 0}, &sv);
    if (!t) return NULL;
    SDL_SetTextureBlendMode(c->tex, SDL_BLENDMODE_NONE);
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(c->tex, SDL_ScaleModeLinear);
#endif
    SDL_RenderCopy(r, c->tex, &c->src, NULL);
    SDL_SetTextureBlendMode(c->tex, SDL_BLENDMODE_BLEND);
    uint32_t *px = malloc((size_t)w * (size_t)h * 4);
    if (px && SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, px, w * 4) != 0) { free(px); px = NULL; }
    fun_target_end(r, &sv);
    SDL_DestroyTexture(t);
    return px;
}

/* The picture's own shape fitted in bw x bh: soft and sharp share the rectangle. */
static void fit(const cover_look_t *c, int bw, int bh, int *w, int *h) {
    int iw = c->iw > 0 ? c->iw : c->src.w, ih = c->ih > 0 ? c->ih : c->src.h;
    float sc = (float)bw / iw;
    if ((float)bh / ih < sc) sc = (float)bh / ih;
    *w = (int)(iw * sc + 0.5f); *h = (int)(ih * sc + 0.5f);
    if (*w > bw) *w = bw;
    if (*h > bh) *h = bh;
    if (*w < 1) *w = 1;
    if (*h < 1) *h = 1;
}

/* At rest: take the sharp picture when it is there, else ask for it (once). */
static void sharpen(SDL_Renderer *r, const game_rom_t *rom, const cover_look_t *c) {
    unsigned serial;
    uint32_t *px;
    int w, h;
    while (cover_job_sharp_take(&serial, &w, &h, &px)) {
        if (serial != H.serial || H.step != ASKED || w != H.w || h != H.h) { free(px); continue; }   /* another game's, an older picture, or for another box */
        put(r, px, H.w, H.h, H.rad);   /* could not be read: the enlarged one stays */
        H.step = SHARP;
    }
    if (H.step == ASKED && !cover_job_sharp_busy()) H.step = SOFT;   /* dropped with the queue (a game was started) */
    if (H.step != SOFT) return;
    char path[640];
    H.step = SHARP;
    if (c->iw <= c->src.w || !games_cover_file(rom, path, sizeof(path))) return;   /* the cached one has every pixel there is */
    if (dev_snapshot_active()) put(r, cover_job_sharp_decode(path, H.w, H.h), H.w, H.h, H.rad);
    else if (cover_job_sharp_post(H.serial, path, H.w, H.h) == 0) H.step = ASKED;
}

int games_hero_look(SDL_Renderer *r, const game_rom_t *rom, SDL_Rect box, int rad, int rest) {
    if (g_r != r) { memset(&H, 0, sizeof(H)); g_show = SHOW_NOTHING; g_r = r; }
    cover_look_t c;
    cover_state_t st = games_cover_look(r, rom, rest, &c);
    int same = H.t && H.bw == box.w && H.bh == box.h && H.rad == rad && !strcmp(H.path, rom->path);
    if (st == COVER_READY) {
        g_fam = c.fam;
        g_show = SHOW_ART;
        if (!same || H.serial != c.serial) {
            int w, h;
            fit(&c, box.w, box.h, &w, &h);
            if (!put(r, enlarge(r, &c, w, h), w, h, rad)) { drop(); g_show = SHOW_NOTHING; return g_fam; }
            snprintf(H.path, sizeof(H.path), "%s", rom->path);
            H.serial = c.serial; H.bw = box.w; H.bh = box.h; H.rad = rad; H.step = SOFT;
        }
        if (rest) sharpen(r, rom, &c);
    } else if (st == COVER_NONE) {
        drop();
        g_fam = glook_fam(rom->con);
        g_show = SHOW_ICON;
        g_icon_con = rom->con;
    } else if (same) g_show = SHOW_ART;   /* read again after a rescan: the old one stays until then */
    else if (g_show != SHOW_ICON || g_icon_con != rom->con) g_show = SHOW_NOTHING;   /* a list without pictures keeps its system's */
    return g_fam;
}

void games_hero_draw(SDL_Renderer *r, const theme_t *th, const game_rom_t *rom, SDL_Rect box, int rad, int icon, int rest) {
    games_hero_look(r, rom, box, rad, rest);
    snprintf(g_at.path, sizeof(g_at.path), "%s", rom->path);
    g_at.at = box; g_at.on = g_show != SHOW_NOTHING;
    if (g_show == SHOW_ART) {
        SDL_Rect d = {box.x + (box.w - H.w) / 2, box.y + (box.h - H.h) / 2, H.w, H.h};
        if (H.opaque && H.h > 2 * rad) { games_corner_copy(r, H.t, d.x, d.y, d.w, d.h, rad, 0); return; }
        SDL_SetTextureBlendMode(H.t, SDL_BLENDMODE_BLEND);
        SDL_RenderCopy(r, H.t, NULL, &d);
    } else if (g_show == SHOW_ICON) games_hero_icon(r, th, rom, box, icon);
}

void games_hero_icon(SDL_Renderer *r, const theme_t *th, const game_rom_t *rom, SDL_Rect box, int icon) {
    SDL_Rect q = {box.x + (box.w - icon) / 2, box.y + (box.h - icon) / 2, icon, icon};
    if (!games_sysart_draw(r, rom->con, q)) games_icon_draw_box(r, games_icon_for_con(rom->con), icon, icon * 6 / 10, q.x, q.y + icon / 5, th->text);
}

void games_hero_gone(void) { g_at.on = 0; }

int games_hero_at(const char *path, SDL_Rect *out) {
    if (!g_at.on || strcmp(g_at.path, path)) return 0;
    *out = g_at.at;
    return 1;
}

SDL_Texture *games_hero_big(SDL_Renderer *r, const game_rom_t *rom, SDL_Rect box, int rad, int *w, int *h) {
    games_hero_look(r, rom, box, rad, 1);
    if (g_show != SHOW_ART || !H.t || strcmp(H.path, rom->path)) return NULL;
    *w = H.w; *h = H.h;
    return H.t;
}

/* ---- the card's colour ---- */

static SDL_Color over(SDL_Color top, SDL_Color under) {
    float a = top.a / 255.0f;
    return (SDL_Color){(Uint8)(under.r + (top.r - under.r) * a + 0.5f), (Uint8)(under.g + (top.g - under.g) * a + 0.5f),
                       (Uint8)(under.b + (top.b - under.b) * a + 0.5f), 255};
}

SDL_Color games_hero_card(const theme_t *th, int fam) {
    SDL_Color c = over(fun_fam(th, fam)->deep, th->bg), step = th->bg;   /* opaque: the wallpaper never decides what can be read */
    step.a = 38;
    for (int n = 0; n < 24 && (fun_contrast(over(th->muted, c), c) < 4.5f || fun_contrast(over(th->text, c), c) < 4.5f); ++n) c = over(step, c);
    return c;
}
