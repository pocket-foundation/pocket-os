/* SPDX-License-Identifier: AGPL-3.0-only */
/* Baked picture boxes of the games screens (games_cell.h). */
#include "domains/games/games_cell.h"
#include "core/draw.h"
#include "core/fun.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_look.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_spot.h"
#include "domains/games/games_ui.h"

#include <stdlib.h>
#include <string.h>

enum { K_MAT = 0, K_ART, K_NAME, K_SYS };
#define CELL_N 32
typedef struct { Uint32 key; int w, h; SDL_Texture *t; Uint32 used; } cell_t;
static cell_t        g_c[CELL_N];
static SDL_Renderer *g_r;
static Uint32        g_tick;

void games_cell_flush(void) {
    for (int i = 0; i < CELL_N; ++i) if (g_c[i].t) SDL_DestroyTexture(g_c[i].t);
    memset(g_c, 0, sizeof(g_c));
}

int games_cell_named(SDL_Renderer *r, const game_rom_t *rom) {
    SDL_Rect src;
    return !games_cover_get_src(r, rom, &src) && !games_cover_pending(rom);
}

static void mat(SDL_Renderer *r, const theme_t *th, const gcell_t *c, int con, int kind) {
    if (!ui_console()) { draw_rect(r, 0, 0, c->w, c->h, kind == K_NAME ? th->surface : th->track); return; }
    if (con == games_ports_con()) { draw_rect(r, 0, 0, c->w, c->h, glook_plain(th)); return; }   /* covers of every shape: a calm one */
    int pat = glook_pat(con);
    SDL_Color fill = fun_fam(th, glook_fam(con))->deep;
    glook_mat(r, 0, 0, c->w, c->h, 0, fill, pat, glook_pat_ink(th, pat == GPAT_DOTS ? 12 : 8), fill);
}

/* Shown whole on the mat; on a wall (name_px) art within 8 % of the cell's shape fills it. */
static void art(SDL_Renderer *r, const gcell_t *c, const game_rom_t *rom) {
    SDL_Rect src;
    if (!games_cover_get_src(r, rom, &src) || src.w <= 0 || src.h <= 0) return;
    float shape = (float)src.w * (float)c->h / ((float)src.h * (float)c->w);
    float slack = rom->con == games_ports_con() ? 0.01f : 0.08f;   /* a port shows a screenshot: nothing of it is cut */
    if (c->name_px && shape > 1.0f - slack && shape < 1.0f + slack) glook_art_fill(r, 0, 0, c->w, c->h, rom);
    else glook_art(r, c->pad, c->pad, c->w - 2 * c->pad, c->h - 2 * c->pad, rom);
}

static void paint(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const gcell_t *c, const game_rom_t *rom, int con, int kind) {
    mat(r, th, c, con, kind);
    if (kind == K_ART) art(r, c, rom);
    else if (kind == K_NAME) {
        int in = c->w < 150 ? 10 : 16, lh = c->name_px + (ui_console() ? 4 : 5);
        gui_wrap(r, f, rom->title, in, in - 2, c->w - 2 * in, c->name_px, lh, (c->h - 2 * in + 4) / lh, FONT_BOLD, th->text);
    } else if (kind == K_SYS) {
        int bh = c->h * 4 / 10, bw = c->w * 3 / 4 > 240 ? 240 : c->w * 3 / 4;   /* a badge is at most 256 */
        games_icon_draw_box(r, games_icon_for_con(con), bw, bh, (c->w - bw) / 2, (c->h - bh) / 2, th->text);
    }
}

/* Painted square on a target, then the corners are cut on the CPU. */
static SDL_Texture *bake(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const gcell_t *c, const game_rom_t *rom, int con, int kind) {
    fun_target_t sv;
    SDL_Texture *t = fun_target_begin(r, c->w, c->h, th->bg, &sv), *out = NULL;
    if (!t) return NULL;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    paint(r, f, th, c, rom, con, kind);
    Uint32 *px = malloc((size_t)c->w * (size_t)c->h * 4);
    int ok = px && SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, px, c->w * 4) == 0;
    fun_target_end(r, &sv);
    SDL_DestroyTexture(t);
    if (ok) {
        for (int y = 0; y < c->h; ++y)
            for (int x = 0; x < c->w; ++x) {
                Uint32 a = (Uint32)(glook_cov(x, y, c->w, c->flat_bottom ? c->h + c->rad : c->h, c->rad) * 255.0f + 0.5f);
                Uint32 *p = &px[(size_t)y * (size_t)c->w + (size_t)x];
                *p = (*p & 0xFFFFFFu) | a << 24;
            }
        out = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, c->w, c->h);
        if (out) SDL_UpdateTexture(out, NULL, px, c->w * 4);
    }
    free(px);
    return out;
}

static void box(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const gcell_t *c, const game_rom_t *rom, int con, int kind) {
    if (g_r != r) { games_cell_flush(); g_r = r; }
    Uint32 k = kind == K_ART || kind == K_NAME ? glook_hash(rom->path, games_cover_gen()) : 0;
    if (kind == K_NAME) k = glook_hash(rom->title, k);   /* renamed by a rescan */
    const Uint32 v[] = {k, (Uint32)kind, (Uint32)con, (Uint32)c->rad, (Uint32)c->pad, (Uint32)c->flat_bottom, (Uint32)c->name_px,
                        (Uint32)ui_console(), (Uint32)th->bg.r << 16 | th->surface.r << 8 | th->text.r,
                        (Uint32)th->track.r << 16 | th->bg.b << 8 | th->text.b};
    k = 2166136261u;
    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) k = (k ^ v[i]) * 16777619u, k ^= k >> 15;
    int hit = -1, old = 0;
    for (int i = 0; i < CELL_N; ++i) {
        if (g_c[i].t && g_c[i].key == k && g_c[i].w == c->w && g_c[i].h == c->h) { hit = i; break; }
        if (g_c[i].used < g_c[old].used) old = i;
    }
    if (hit < 0) {
        SDL_Texture *t = bake(r, f, th, c, rom, con, kind);
        if (!t) { draw_rrect(r, x, y, c->w, c->h, c->rad, th->track); return; }
        if (g_c[old].t) SDL_DestroyTexture(g_c[old].t);
        g_c[old] = (cell_t){k, c->w, c->h, t, 0};
        hit = old;
    }
    g_c[hit].used = ++g_tick;
    games_corner_copy(r, g_c[hit].t, x, y, c->w, c->h, c->rad, c->flat_bottom);
}

void games_cell_draw(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const gcell_t *c, const game_rom_t *rom) {
    SDL_Rect src;
    int kind = games_cover_get_src(r, rom, &src) ? K_ART : games_cover_pending(rom) ? K_MAT : c->name_px ? K_NAME : K_SYS;
    box(r, f, th, x, y, c, rom, rom->con, kind);
}

void games_cell_mat(SDL_Renderer *r, const theme_t *th, int x, int y, const gcell_t *c, int con) {
    box(r, NULL, th, x, y, c, NULL, con, K_MAT);
}

void games_cell_sys(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, const gcell_t *c, int con) {
    box(r, f, th, x, y, c, NULL, con, K_SYS);
}

void games_mark_heart(SDL_Renderer *r, const theme_t *th, int x, int y, int d) {
    draw_disc(r, x + d / 2, y + d / 2, d, fun_fam(th, FAM_RED)->tint);
    games_icon_draw(r, GICON_HEART, d / 2, x + d / 4, y + d / 4, th->danger_ink);
}

void games_mark_play(SDL_Renderer *r, const theme_t *th, int x, int y, int d) {
    draw_disc(r, x + d / 2, y + d / 2, d, th->play);
    sprite_glyph(r, GLYPH_PLAY, d * 17 / 30, x + d / 2 + d / 30, y + d / 2, th->play_fg);
}

void games_mark_done(SDL_Renderer *r, const theme_t *th, int x, int y, int d) {
    draw_disc(r, x + d / 2, y + d / 2, d, th->esc);
    kb_check(r, x + d / 2, y + d / 2, d * 7 / 12, th->esc_fg);
}

void games_cell_focus(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, SDL_Rect q, int rad, int px, const game_rom_t *rom) {
    int has = games_has_spot(rom), con = ui_console(), pd = con ? 36 : 28, hd = con ? 40 : 32, named = games_cell_named(r, rom);
    if (named) {   /* no picture: the name is all there is, on the focus plate */
        int in = con ? 14 : 12, lh = px + 5, room = q.h - 2 * in - (has || rom->favorite ? pd : 0);
        draw_rrect(r, q.x, q.y, q.w, q.h, rad, th->inv_fill);
        gui_wrap(r, f, rom->title, q.x + in, kb_ty(q.y + in + lh / 2, px), q.w - 2 * in, px, lh, room / lh, FONT_BOLD, th->inv_fg);
    } else {
        const gcell_t c = {q.w, q.h, rad, 7, 0, px};
        games_cell_draw(r, f, th, q.x, q.y, &c, rom);
        int bw = q.w * 6 / 10;
        draw_rrect(r, q.x + (q.w - bw) / 2, q.y + q.h + 3, bw, 6, 3, th->inv_fill);
    }
    if (rom->favorite) games_mark_heart(r, th, q.x + q.w - hd - 8, named ? q.y + q.h - hd - 8 : q.y + 8, hd);
    if (has) games_mark_play(r, th, q.x + 8, q.y + q.h - pd - 8, pd);
    if (rom->finished) games_mark_done(r, th, q.x + q.w - pd - 8, q.y + q.h - pd - 8 - (named && rom->favorite ? hd + 8 : 0), pd);
}
