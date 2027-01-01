/* SPDX-License-Identifier: AGPL-3.0-only */
/* The tile about the chosen game at the left of its wall or list, in the new look (games_dots.h): the whole cover, the
 * name, what is known, and where the player stopped. The cover is games_hero.h's, so a game still opens out of it. */
#include "core/dots.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/ui.h"
#include "domains/games/games_dots.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_hero.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_spot.h"

#include <stdio.h>
#include <string.h>

#define X   22
#define W  276
#define Y0  84
#define CW 274    /* the cover's box */
#define CH 264
#define END (DK_SIDE.y + DK_SIDE.h - 14)

/* The cover from the top left, whole; returns the y under it. */
static int cover(const dk_t *k, const game_rom_t *rom, int rest) {
    const SDL_Rect box = {X - 2, Y0, CW, CH};
    int w = 0, h = 0;
    games_hero_look(k->r, rom, box, 12, rest);
    int shows = games_hero_shows(&w, &h);
    if (shows == 2) {
        games_hero_draw(k->r, k->th, rom, (SDL_Rect){box.x - (CW - w) / 2, box.y - (CH - h) / 2, CW, CH}, 12, 0, rest);
        games_hero_stands(rom->path, (SDL_Rect){box.x, box.y, w, h});
        return Y0 + h;
    }
    gd_size(k->r, rom, CW, CH, 0, &w, &h);
    const SDL_Rect q = {box.x, box.y, w, h};
    if (shows == 1) { gd_tag_box(k->r, k->th, q, 12, rom->con); games_hero_stands(rom->path, q); }
    else draw_rrect(k->r, q.x, q.y, w, h, 12, k->th->surface_2);
    return Y0 + h;
}

static void portmaster(const dk_t *k) {
    const SDL_Rect q = {X - 2, Y0, CW, 206};
    draw_rrect(k->r, q.x, q.y, q.w, q.h, 12, k->th->surface_2);
    dots_pic(k->r, "port", q.x + q.w / 2, q.y + q.h / 2, 9, k->th->muted, DOTS_CENTER);
    int y = q.y + q.h + 20;
    y += dk_title(k, "PortMaster", X, y, W, 42, 32, 1, k->th->text) + 18;
    dk_text(k, "Find, install and remove free games. Needs Wi-Fi.", X, y, W, 21, 6, FONT_MEDIUM, k->th->muted);
}

typedef struct { const char *name, *value; } fact_t;

void gd_side(const dk_t *k, const game_rom_t *rom, const char *tail, int name_sys, int rest) {
    dk_tile(k, DK_SIDE);
    if (games_is_portmaster(rom->path)) { games_hero_free(); portmaster(k); return; }
    const game_facts_t *g = games_facts(rom, rest);
    int port = rom->con == games_ports_con(), spot = games_has_spot(rom), y = cover(k, rom, rest) + 18;
    char t[128];
    gd_lines(k->f, rom->title, tail, 28, W, spot ? 2 : 3, t, sizeof(t));
    y += dk_title(k, t, X, y, W, 42, 28, spot || g->block ? 2 : 3, k->th->text) + 12;
    if (g->block) {   /* why it cannot start, before anything else */
        int px = ui_px(19), h = px + 18, w = font_measure(k->f, g->block, px, FONT_SEMIBOLD) + 28;
        if (w > W) w = W;
        draw_rrect(k->r, X, y, w, h, 12, k->th->inv_fill);
        font_draw_ellipsis(k->f, k->r, g->block, X + 14, kb_ty(y + h / 2, px), w - 26, px, FONT_SEMIBOLD, k->th->inv_fg);
        y += h + 10;
    }
    const char *sub = name_sys || port || !g->meta[0] ? games_wall_label(rom->con) : g->meta;
    int px = ui_px(20), step = ui_px(29);
    while (px > 16 && font_measure(k->f, sub, px, FONT_MEDIUM) > W) --px;
    font_draw_ellipsis(k->f, k->r, sub, X, kb_ty(y + step / 2, px), W, px, FONT_MEDIUM, k->th->muted);
    y += step + 4;
    char slots[12] = "", discs[12] = "", saved[32] = "";
    if (g->slots) snprintf(slots, sizeof(slots), "%d", g->slots);
    if (g->discs > 1) snprintf(discs, sizeof(discs), "%d", g->discs);
    if (g->saved && !g->block && strlen(g->sticker) > 6) snprintf(saved, sizeof(saved), "%s", g->sticker + 6);   /* "Saved 2 h ago" */
    const fact_t f[] = {{"Played", g->time[0] ? g->time : g->was_played ? "Under a minute" : g->saved ? "" : "Never"},
                        {saved[0] ? "Saved" : "Last played", saved[0] ? saved : g->played},
                        {"Finished", !rom->finished ? "" : g->finished[0] ? g->finished : "Yes"}, {"Achievements", g->achv},
                        {"Made by", rom->maker ? rom->maker : ""}, {"Players", g->players}, {"Save states", slots}, {"Discs", discs}};
    int most = spot ? 3 : 8, end = spot ? 566 : END;
    for (int i = 0, n = 0; i < 8 && n < most && y + step <= end; ++i) {
        if (!f[i].value[0]) continue;
        dk_fact(k, X, y + step / 2, W, f[i].name, f[i].value);
        y += step; ++n;
    }
    y += 10;
    if (!spot || END - y < 90) return;
    SDL_Rect q = {X - 4, y, W + 8, END - y + 2};
    if (q.h > q.w * 3 / 4) { q.y += q.h - q.w * 3 / 4; q.h = q.w * 3 / 4; }
    games_spot_fill(k->r, rom, q, 12, k->th->surface, rest);
}
