/* SPDX-License-Identifier: AGPL-3.0-only */
/* Console ui wall: the L1 / R1 system chips and the details panel of the
 * focused game (docs/ux/02-content-and-utility-apps.md §1.1b): one card of a
 * fixed size in the colour of its cover, the cover whole (games_hero.h; its place
 * on the wall is a small one), the title and only facts the device knows, or
 * where the player stopped. */
#include "core/draw.h"
#include "core/fun.h"
#include "core/kb.h"
#include "core/ui.h"
#include "domains/games/games_cell.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_hero.h"
#include "domains/games/games_letters.h"
#include "domains/games/games_look.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_spot.h"
#include "domains/games/games_sysart.h"
#include "domains/games/games_ui.h"
#include "domains/games/games_wall_con.h"

#include <stdio.h>
#include <string.h>

/* ---- chips ---- */

static int chip_w(font_ctx_t *f, const char *name, const char *cnt, int cur) {
    int cw = cnt[0] ? 8 + font_measure(f, cnt, ui_px(20), FONT_BOLD) : 0;   /* no count: no "0" */
    return 36 + font_measure(f, name, ui_px(20), FONT_BOLD) + cw + (cur ? 20 : 0);
}

static int keycap_w(font_ctx_t *f, const char *k) {
    int w = font_measure(f, k, ui_px(20), FONT_BOLD) + 24;
    return w < 44 ? 44 : w;
}

static int keycap(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, const char *k) {
    int px = ui_px(20), w = keycap_w(f, k);
    draw_rrect(r, x, GW_CHIPS - 22, w, 44, 22, th->surface_2);
    font_draw_center(f, r, k, x + w / 2, kb_ty(GW_CHIPS, px), px, FONT_BOLD, th->text);
    return w;
}

void games_wall_chips(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int tab) {
    int nt = games_wall_tab_count(), rpx = ui_px(20);
    char names[WALL_TABS][16], cnts[WALL_TABS][12];
    int ws[WALL_TABS], here = 0;
    for (int i = 0; i < nt; ++i) {
        int c = games_wall_tab_con(i), n;
        kb_copy(names[i], sizeof(names[i]), games_wall_tab_short(i));
        n = games_wall_game_count(c);
        if (n > 0) snprintf(cnts[i], sizeof(cnts[i]), "%d", n);
        else cnts[i][0] = '\0';
        if (c == WALL_TAB_TIME || c == WALL_TAB_SAVES || c == WALL_TAB_COVERS) { ws[i] = -10; continue; }   /* not walls: L1 / R1 pass it by */
        ws[i] = chip_w(f, names[i], cnts[i], i == tab);
        if (i == tab) here = n;
    }
    int rw = 0;   /* the letter keys, once there is something to jump through */
    if (here > GAMES_LETTERS_MIN && games_wall_tab_con(tab) != WALL_TAB_REC) {
        rw = font_measure(f, "Letter", rpx, FONT_SEMIBOLD);
        font_draw_right(f, r, "Letter", 992, kb_ty(GW_CHIPS, rpx), rpx, FONT_SEMIBOLD, th->muted);
        rw += 10 + keycap(r, f, th, 992 - rw - 10 - keycap_w(f, "L2 R2"), "L2 R2");
    }
    /* edge scrolling: the strip moves only when the current chip would leave it */
    static int first;
    int avail = 960 - rw - 24 - 2 * (44 + 10), cnt = 0;
    if (first > tab) first = tab;
    for (;;) {
        int x = 0;
        cnt = 0;
        for (int i = first; i < nt && x + ws[i] <= avail; ++i) { x += ws[i] + 10; ++cnt; }
        if (tab < first + cnt || first >= tab) break;
        ++first;
    }
    int x = 32 + keycap(r, f, th, 32, "L1") + 10;
    for (int i = first; i < first + cnt; ++i) {
        if (ws[i] < 0) continue;
        int cur = i == tab, c = games_wall_tab_con(i), cx = x + 18, fam = glook_fam(c);
        if (cur) {
            draw_rrect(r, x, GW_CHIPS - 24, ws[i], 48, 24, fun_fam(th, fam)->deep);
            draw_rrect(r, cx, GW_CHIPS - 6, 12, 12, 6, glook_ink(th, fam));
            cx += 20;
        }
        SDL_Color fg = cur ? th->text : th->muted;
        cx += font_draw(f, r, names[i], cx, kb_ty(GW_CHIPS, ui_px(20)), ui_px(20), FONT_BOLD, fg) + 8;
        if (cnts[i][0]) font_draw(f, r, cnts[i], cx, kb_ty(GW_CHIPS, ui_px(20)), ui_px(20), FONT_BOLD, fg);
        x += ws[i] + 10;
    }
    keycap(r, f, th, x, "R1");
}

/* ---- details panel ---- */

#define DX   32
#define DW   352
#define DH   (682 - GW_TOP)
#define TX   (DX + 20)
#define TW   312
#define PAD  14
#define CB_Y (GW_TOP + 18)
#define CB_H 272   /* the cover's box: TW x CB_H */

typedef struct { const char *label, *value; } fact_t;

static void fact(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int cy, const fact_t *k) {
    int px = ui_px(20), lw = font_measure(f, k->label, px, FONT_SEMIBOLD), vw = font_measure(f, k->value, px, FONT_SEMIBOLD);
    if (vw > TW - 16 - lw) vw = TW - 16 - lw;   /* a long studio name: the value is cut, the label stays */
    font_draw(f, r, k->label, TX, kb_ty(cy, px), px, FONT_SEMIBOLD, th->muted);
    font_draw_ellipsis(f, r, k->value, TX + TW - vw, kb_ty(cy, px), vw + 2, px, FONT_SEMIBOLD, th->text);
}

/* What is known, the first that fit between top and the card's bottom, standing on it. */
static void facts(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const game_rom_t *rom, const game_facts_t *k, int top) {
    char slots[16] = "", discs[16] = "";
    if (k->slots) snprintf(slots, sizeof(slots), "%d", k->slots);
    if (k->discs > 1) snprintf(discs, sizeof(discs), "%d", k->discs);
    int saved = k->saved && !k->block && strlen(k->sticker) > 6;   /* "saved 2 h ago" */
    const fact_t all[] = {{"Finished", !rom->finished ? "" : k->finished[0] ? k->finished : "Yes"}, {saved ? "Saved" : "Last played", saved ? k->sticker + 6 : k->was_played ? k->played : k->saved ? "" : "Not yet"},
                          {"Play time", k->time}, {"Achievements", k->achv},
                          {"Made by", rom->maker ? rom->maker : ""}, {"Players", k->players}, {"Save states", slots}, {"Discs", discs}};
    const fact_t *show[8];
    fact_t of[8];
    memcpy(of, all, sizeof(of));
    if (rom->con == games_ports_con()) {   /* the two things known about every port, the order of docs/portmaster-mock.html */
        of[1] = (fact_t){"Play time", k->time[0] || k->was_played ? k->time : "None"};
        of[2] = all[1];
    }
    int p = ui_px(32), end = GW_TOP + DH - PAD, room = (end - top) / p, n = 0;
    for (int i = 0; i < 8; ++i) if (of[i].value[0] && n < room) show[n++] = &of[i];
    for (int i = 0; i < n; ++i) fact(r, f, th, end - (n - i) * p + p / 2, show[i]);
}

/* Where the player stopped, with "saved / 2 h ago" beside it. */
static void spot(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const game_rom_t *rom, const game_facts_t *k, int rest) {
    int y = GW_TOP + DH - PAD - SPOT_STRIP_H, x = TX + SPOT_STRIP_W + 16, w = TX + TW - x, px = ui_px(22), sp = ui_px(20);
    if (!games_spot_strip(r, rom, TX, y, rest)) draw_rrect(r, TX, y, SPOT_STRIP_W, SPOT_STRIP_H, 10, (SDL_Color){th->bg.r, th->bg.g, th->bg.b, 80});
    const char *ago = strlen(k->sticker) > 6 ? k->sticker + 6 : "";
    while (px > 20 && font_measure(f, ago, px, FONT_BOLD) > w) --px;   /* "59 min ago" stays whole in large text */
    games_mark_play(r, th, x, y + 4, 40);
    font_draw(f, r, "Saved", x, kb_ty(y + SPOT_STRIP_H - 30 - sp, sp), sp, FONT_SEMIBOLD, th->muted);
    font_draw_ellipsis(f, r, ago, x, kb_ty(y + SPOT_STRIP_H - 18, px), w, px, FONT_BOLD, th->text);
}

/* PortMaster is no game: what it is for. */
static void portmaster(SDL_Renderer *r, font_ctx_t *f, const theme_t *th) {
    int tpx = ui_px(28), tl = ui_px(34), px = ui_px(22), y = CB_Y + CB_H + ui_px(10);
    draw_rrect(r, DX, GW_TOP, DW, DH, 28, glook_plain(th));
    games_sysart_draw(r, games_ports_con(), (SDL_Rect){TX + (TW - 96) / 2, CB_Y + (CB_H - 96) / 2, 96, 96});
    font_draw(f, r, "PortMaster", TX, kb_ty(y + tl / 2, tpx), tpx, FONT_BOLD, th->text);
    y += tl + 8;
    gui_wrap(r, f, "Find, install and remove free games. Needs Wi-Fi.", TX, kb_ty(y + ui_px(30) / 2, px), TW, px, ui_px(30), 4, FONT_MEDIUM, th->muted);
}

void games_wall_detail(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const game_rom_t *rom, int name_sys, int rest) {
    if (games_is_portmaster(rom->path)) { games_hero_free(); portmaster(r, f, th); return; }
    int port = rom->con == games_ports_con();
    const game_facts_t *k = games_facts(rom, rest);
    const SDL_Rect box = {TX, CB_Y, TW, CB_H};
    int px = ui_px(20), sl = ui_px(28), tpx = ui_px(28), tl = ui_px(34), has = games_has_spot(rom);
    int fam = games_hero_look(r, rom, box, 14, rest);
    draw_rrect(r, DX, GW_TOP, DW, DH, 28, port ? glook_plain(th) : games_hero_card(th, fam));   /* a port's card stays plain */
    games_hero_draw(r, th, rom, box, 14, 232, rest);

    int y = CB_Y + CB_H + ui_px(10), end = GW_TOP + DH - PAD - (has ? SPOT_STRIP_H + 6 : 0);
    y += tl * gui_wrap(r, f, rom->title, TX, kb_ty(y + tl / 2, tpx), TW, tpx, tl, has || k->block ? 2 : 3, FONT_BOLD, th->text);
    if (k->block) {   /* why it cannot start: before anything else */
        int w = font_measure(f, k->block, px, FONT_BOLD) + 28, h = ui_px(34);
        if (w > TW) w = TW;
        draw_rrect(r, TX, y + 4, w, h, h / 2, th->play);
        font_draw_ellipsis(f, r, k->block, TX + 14, kb_ty(y + 4 + h / 2, px), w - 24, px, FONT_BOLD, th->play_fg);
        y += h + 8;
    }
    char tm[72] = "";
    if (has && rom->finished) snprintf(tm, sizeof(tm), "%s", k->line);
    else if (has && k->time[0]) snprintf(tm, sizeof(tm), "%s played", k->time);   /* no spot: a fact of its own below */
    const char *sub[3] = {port ? "Port" : name_sys || !k->meta[0] ? games_wall_label(rom->con) : "", tm, k->meta};
    for (int i = 0; i < 3; ++i) {
        if (!sub[i][0] || y + sl > end) continue;
        font_draw_ellipsis(f, r, sub[i], TX, kb_ty(y + sl / 2, px), TW, px, FONT_SEMIBOLD, th->muted);
        y += sl;
    }
    if (has) spot(r, f, th, rom, k, rest);
    else facts(r, f, th, rom, k, y);
}
