/* SPDX-License-Identifier: AGPL-3.0-only */
/* "What to play" in the new look: a hand of covers in a tile, the game's name in one beside it and why it is there in a
 * third (games_suggest.h). How the cards move is games_suggest_move.c. */
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_cover_job.h"
#include "domains/games/games_suggest_priv.h"
#include "core/fun.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static SDL_Texture *g_photo;   /* the saved spot of the top card */
static unsigned     g_key;

void sd_free(void) { if (g_photo) SDL_DestroyTexture(g_photo); g_photo = NULL; g_key = 0; }

/* A card is the cover itself, art = w x h pixels; without one it is a light card with the name. */
SDL_Texture *sd_face(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *p, const uint32_t *art, int *w, int *h) {
    dk_t k = gd_kit(ctx, r);
    fun_target_t sv;
    if (!art) { *w = 340; *h = 440; }
    SDL_Texture *t = fun_target_begin(r, *w, *h, art ? k.th->surface_2 : DOTS_ON, &sv), *a;
    if (!t) return NULL;
    if (art && (a = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, *w, *h)) != NULL) {
        SDL_UpdateTexture(a, NULL, art, *w * 4);
        SDL_SetTextureBlendMode(a, SDL_BLENDMODE_BLEND);
        SDL_RenderCopy(r, a, NULL, NULL);
        SDL_DestroyTexture(a);
    } else if (!art) {
        const game_rom_t *rom = games_wall_rom(&p->ref);
        dk_t dry = {NULL, k.f, k.th};
        int th = dk_title(&dry, rom->title, 0, 0, 290, 40, 26, 5, k.th->text);
        dk_title(&k, rom->title, 25, 200 - th / 2, 290, 40, 26, 5, k.th->text);
        dots_caps(r, games_lib_console(rom->con)->tag, 25, 386, 3.6f, DOTS_ON_MUT, DOTS_LEFT);
    }
    fun_target_end(r, &sv);
    return t;
}

/* The back of every card, and the last one: a field of dots with a question in it. */
SDL_Texture *sd_back(SDL_Renderer *r) {
    fun_target_t sv;
    SDL_Texture *t = fun_target_begin(r, SD_W, SD_H, DOTS_ON, &sv);
    if (!t) return NULL;
    dots_field(r, 20, 20, 15, 20, 0, 20, 0.36f, DOTS_ON_OFF, DOTS_ON_OFF);
    draw_rect(r, 100, 140, 140, 160, DOTS_ON);
    dots_text(r, "?", SD_W / 2, 154, 11, DOTS_ON_MUT, DOTS_CENTER);
    fun_target_end(r, &sv);
    return t;
}

static void photo(const dk_t *k, const pick_t *p, const scard_t *c) {
    if (g_key != p->key) {
        sd_free();
        if ((g_photo = SDL_CreateTexture(k->r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, SC_PH_W, SC_PH_H)) == NULL) return;
        SDL_UpdateTexture(g_photo, NULL, c->photo, SC_PH_W * 4);
        g_key = p->key;
    }
    gd_fill(k, g_photo, &(SDL_Rect){9, 9, SC_PH_W - 18, SC_PH_H - 18}, (SDL_Rect){SCREEN_W - 26 - 164, 566, 164, 112}, 14, k->th->surface);
}

void sd_page(app_ctx_t *ctx, SDL_Renderer *r, const pick_t *p, int n, int i, int busy, const char *what) {
    dk_t k = gd_kit(ctx, r);
    const theme_t *th = k.th;
    const SDL_Rect a = {646, 6, 372, 372}, b = {646, 390, 372, 308};
    char s[128];
    dots_round(r, (SDL_Rect){6, 6, SD_TW, SD_TH}, DK_R, th->bg);
    gd_center(&k, what, 320, 40, 560, ui_px(19), FONT_SEMIBOLD, th->muted);
    int m = n - 1, dots = m > 24 ? 24 : m, at = m > 1 ? i * (dots - 1) / (m - 1) : 0, x = 320 - dots * 9;   /* the last card has no dot */
    if (dots > 1 && !busy) {
        gd_dots(&k, x, 664, dots, 1, 0, dots, 18, 0.76f, th->track);
        if (i < m) gd_dots(&k, x + at * 18, 664, 1, 1, 0, 1, 18, 0.9f, DOTS_LIVE);
    }
    dk_tile(&k, a);
    dk_tile(&k, b);
    if (busy) return;   /* the trick: nobody knows yet */
    if (p->ref.con < 0) {
        int y = 30 + dk_title(&k, "That's all of them", 668, 30, 330, 48, 30, 3, th->text) + 14;
        dk_text(&k, "Left goes back to the last one", 668, y, 330, 21, 3, FONT_MEDIUM, th->muted);
        dk_text(&k, ui_ab("A shuffles them again"), 668, 416, 330, 28, 4, FONT_SEMIBOLD, th->text);
        return;
    }
    const game_rom_t *rom = games_wall_rom(&p->ref);
    const scard_t *c = sc_find(p);
    int y = 28 + dk_title(&k, rom->title, 666, 28, 336, 50, 30, 4, th->text) + 18;
    dots_caps(r, games_lib_console(rom->con)->tag, 668, y, 4.4f, th->text, DOTS_LEFT);
    y += 48;
    y += dk_text(&k, games_wall_label(rom->con), 668, y, 330, 20, 1, FONT_SEMIBOLD, th->muted) + 2;
    games_pick_line(p, s, sizeof(s));
    char *dot = strstr(s, " \xC2\xB7 ");
    if (dot) memmove(dot, ", ", 2), memmove(dot + 2, dot + 4, strlen(dot + 4) + 1);
    if (s[0] && y < a.y + a.h - 28) dk_text(&k, s, 668, y, 330, 20, 1, FONT_SEMIBOLD, th->muted);
    dk_text(&k, "Why this one", 668, 412, 330, 20, 1, FONT_SEMIBOLD, th->muted);
    games_pick_why(p, s, sizeof(s));
    dk_text(&k, s, 668, 412 + ui_px(20) + 14, 330, ui_px(28) > 32 ? 26 : 28, 3, FONT_SEMIBOLD, th->text);
    if (c && c->photo) photo(&k, p, c);
}

void sd_none(app_ctx_t *ctx, SDL_Renderer *r, int finished, const char *what) {
    dk_t k = gd_kit(ctx, r);
    gd_page(&k);
    dk_empty(&k, (SDL_Rect){6, 6, 1012, 692}, "cards", "Nothing to suggest",
             finished ? "Every game here is finished. L1 and R1 look at the other systems." : "No game here can be played yet. L1 and R1 look at the other systems.");
    gd_center(&k, what, SCREEN_W / 2, 40, 800, ui_px(19), FONT_SEMIBOLD, k.th->muted);
}
