/* SPDX-License-Identifier: AGPL-3.0-only */
/* Big picture in the new look (games_dots.h): one cover, the two beside it smaller and darker, its name large. The covers
 * and the slide from one to the next are games_big.c's. */
#include "core/draw.h"
#include "core/kb.h"
#include "core/ui.h"
#include "domains/games/games_big.h"
#include "domains/games/games_dots.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_hero.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TOP  78
#define GAP  24
#define SMALL 0.74f   /* the ones beside it */

static float part(float d) { return d < 1 ? d : 1; }
static float grown(float d) { return 1 - (1 - SMALL) * part(d); }

static void cover(const dk_t *k, const wall_ref_t *refs, int n, int i, int cx, float d) {
    const game_rom_t *rom = games_wall_rom(&refs[i]);
    SDL_Texture *t;
    int w, h, known = games_big_card(rom, &t, &w, &h);
    w = (int)((float)w * grown(d) + 0.5f); h = (int)((float)h * grown(d) + 0.5f);
    const SDL_Rect q = {cx - w / 2, TOP + (GAMES_BIG_H - h) / 2, w, h};
    if (q.x >= SCREEN_W || q.x + w <= 0) return;
    if (t) {
#if SDL_VERSION_ATLEAST(2, 0, 12)
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
#endif
        SDL_RenderCopy(k->r, t, NULL, &q);
    } else {
        draw_rrect(k->r, q.x, q.y, w, h, 16, k->th->surface);
        if (known) {   /* it has no cover: its name, and its system */
            char tail[40], s[128];
            gd_tail(refs, n, i, tail, sizeof(tail));
            gd_lines(k->f, rom->title, tail, 28, w - 64, 5, s, sizeof(s));
            dk_title(k, s, q.x + 32, q.y + 32, w - 64, 44, 28, 5, k->th->text);
            if (h > 180) dots_caps(k->r, gd_tag(rom->con), q.x + 32, q.y + h - 60, 4, k->th->muted, DOTS_LEFT);
        }
    }
    if (d <= 0.01f) return;
    SDL_Color v = k->th->bg;
    v.a = (Uint8)((float)(ui_light() ? 90 : 140) * part(d) + 0.5f);
    draw_rect(k->r, q.x, q.y, w, h, v);
}

static void add(char *s, size_t cap, const char *t) {
    size_t l = strlen(s);
    if (t[0] && l < cap) snprintf(s + l, cap - l, "%s%s", l ? ", " : "", t);
}

static void caption(const dk_t *k, const wall_ref_t *refs, int n, int sel, int rest) {
    const game_rom_t *rom = games_wall_rom(&refs[sel]);
    const game_facts_t *g = games_facts(rom, rest);
    char tail[40], s[220] = "", t[64] = "";
    int px = 54, y = TOP + GAMES_BIG_H + 48, w;
    while ((w = font_measure(k->f, rom->title, px, FONT_SEMIBOLD)) > 940 && px > 32) px -= 2;   /* a long name gives way before it is cut */
    gd_tail(refs, n, sel, tail, sizeof(tail));
    gd_line(k->f, rom->title, tail, px, FONT_SEMIBOLD, 940, s, sizeof(s));
    font_draw_center(k->f, k->r, s, SCREEN_W / 2, kb_ty(y, px), px, FONT_SEMIBOLD, k->th->text);
    s[0] = '\0';
    add(s, sizeof(s), games_wall_label(rom->con));
    if (rom->genre) { kb_sentence(t, sizeof(t), rom->genre); add(s, sizeof(s), t); }
    add(s, sizeof(s), g->released);
    if (g->time[0]) snprintf(t, sizeof(t), "played %s", g->time);
    else if (g->played[0]) snprintf(t, sizeof(t), "last played %s", g->played);
    else snprintf(t, sizeof(t), "%s", g->was_played || g->saved || g->block ? "" : "never played");
    if (!strncmp(t, "last played T", 13) || !strncmp(t, "last played Y", 13)) t[12] = (char)(t[12] | 32);   /* today, yesterday */
    add(s, sizeof(s), t);
    if (!g->block && games_has_spot(rom)) { snprintf(t, sizeof(t), "%s", g->sticker); if (t[0] == 'S') t[0] = 's'; add(s, sizeof(s), t); }
    int sp = ui_px(21), bw = g->block ? font_measure(k->f, g->block, sp, FONT_SEMIBOLD) + 28 : 0, m = 34 * (rom->favorite + rom->finished), room = 960 - m - (bw ? bw + 14 : 0);
    while (sp > 17 && font_measure(k->f, s, sp, FONT_MEDIUM) > room) --sp;
    int sw = font_measure(k->f, s, sp, FONT_MEDIUM);
    if (sw > room) sw = room;
    int x = (SCREEN_W - sw - m - (bw ? bw + 14 : 0)) / 2;
    y += 58;
    if (bw) {
        draw_rrect(k->r, x, y - sp / 2 - 9, bw, sp + 18, 12, k->th->inv_fill);
        font_draw(k->f, k->r, g->block, x + 14, kb_ty(y, ui_px(21)), ui_px(21), FONT_SEMIBOLD, k->th->inv_fg);
        x += bw + 14;
    }
    if (rom->favorite) { dots_pic(k->r, "heart", x + 12, y, 2.1f, k->th->text, DOTS_CENTER); x += 34; }
    if (rom->finished) { dots_pic(k->r, "tick", x + 12, y, 2.0f, k->th->text, DOTS_CENTER); x += 34; }
    font_draw_ellipsis(k->f, k->r, s, x, kb_ty(y, sp), sw + 1, sp, FONT_MEDIUM, k->th->muted);
}

void gd_big_render(const dk_t *k, int tab, const wall_ref_t *refs, int n, int sel, int rest) {
    float pos = games_big_near(k->r, k->th, tab, refs, n, sel);
    int c0 = (int)floorf(pos), w, h, w1;
    SDL_Texture *t;
#define WIDE(i) (games_big_card(games_wall_rom(&refs[i]), &t, &w1, &h), (float)w1 * grown(fabsf((float)(i) - pos)))
    if (c0 < 0) c0 = 0;
    if (c0 > n - 1) c0 = n - 1;
    float w0 = WIDE(c0), x0 = SCREEN_W / 2.0f;
    if (c0 + 1 < n) x0 -= (pos - (float)c0) * ((w0 + WIDE(c0 + 1)) / 2 + GAP);
    for (int dir = 1; dir >= -1; dir -= 2) {
        float x = x0, pw = w0;
        for (int i = c0; i >= 0 && i < n && abs(i - c0) <= 3; i += dir) {
            float wi = WIDE(i);
            if (i != c0) x += (float)dir * ((pw + wi) / 2 + GAP);
            pw = wi;
            if (i != c0 || dir > 0) cover(k, refs, n, i, (int)floorf(x + 0.5f), fabsf((float)i - pos));
        }
    }
#undef WIDE
    const game_rom_t *rom = games_wall_rom(&refs[sel]);
    games_big_card(rom, &t, &w, &h);
    int side = w > h ? w : h;   /* where the cover steps forward from when the game opens */
    games_hero_stands(rom->path, (SDL_Rect){(SCREEN_W - side) / 2, TOP + (GAMES_BIG_H - side) / 2, side, side});
    caption(k, refs, n, sel, rest);
}
