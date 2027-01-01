/* SPDX-License-Identifier: AGPL-3.0-only */
/* The Cheats page of a running game in the new look: the list, how many are on, the options, the question before the
 * first one and the choice of a cheat list. What the buttons do stays in games_cheats.c and its neighbours. */
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_cheats_priv.h"
#include "core/kb.h"
#include "core/osk.h"

#include <stdio.h>
#include <string.h>

#define TOP 76
static int step(void) { return ui_px(62); }
int gc_dots_page(void) { return (DK_BOT - TOP) / step() - 1; }

/* "[Lives] Never lose one" -> the tag in its own place. */
static const char *split(const char *d, char *tag, size_t cap) {
    const char *e = d[0] == '[' ? strchr(d, ']') : NULL;
    tag[0] = '\0';
    if (!e || e - d >= 24 || !e[1]) return d;
    snprintf(tag, cap, "%.*s", (int)(e - d - 1), d + 1);
    for (d = e + 1; *d == ' '; ++d) {}
    return d;
}

static const char *from(const cs_entry_t *e) {
    return e->from == CS_FROM_MINE ? "Your own cheat" : e->from == CS_FROM_SD ? "From your cheat file" : cheat_store_db_on_card() ? "From the cheat list" : "Built-in";
}

static int item_h(int i) {
    const cs_entry_t *c = cheat_store_get(gc_entry_at(i));
    return c && c->kind == CS_SECTION ? ui_px(44) : step();
}

static void item(const dk_t *k, int i, int y) {
    const cs_entry_t *c = cheat_store_get(gc_entry_at(i));
    int foc = i == g_gc.sel && !g_gc.fld, h = item_h(i);
    char tag[24], sub[160], s[CS_DESC];
    SDL_Rect q = {12, y, 622, h - 6};
    if (gc_entry_at(i) == CK_ADD) {
        dk_row(k, q, &(dk_row_t){.label = "Add a code", .art_w = 50}, foc, 1);
        gd_plus(k, q.x + 38, y + q.h / 2, 4.4f, kb_row_fg(k->th, foc));
    } else if (c && c->kind == CS_SECTION) {
        kb_sentence(s, sizeof(s), c->desc);
        font_draw_ellipsis(k->f, k->r, s, 30, kb_ty(y + h / 2 + 4, ui_px(18)), 590, ui_px(18), FONT_SEMIBOLD, k->th->muted);
    } else if (c) {
        const char *name = split(c->desc, tag, sizeof(tag));
        if (cheat_store_opt(CSO_CODES)) snprintf(sub, sizeof(sub), "%s%s%.120s", tag, tag[0] ? ", " : "", c->code);
        else snprintf(sub, sizeof(sub), "%s", tag);
        dk_plate(k, q, 30, foc, 0);
        int x = gd_switch(k, c->on, q.x + q.w - 18, y + q.h / 2, foc) - 14 - 30, px = ui_px(22), sp = ui_px(18), cy = y + q.h / 2;
        font_draw_ellipsis(k->f, k->r, name, 30, kb_ty(sub[0] ? cy - sp * 6 / 10 - 1 : cy, px), x, px, FONT_SEMIBOLD, kb_row_fg(k->th, foc));
        if (sub[0]) font_draw_ellipsis(k->f, k->r, sub, 30, kb_ty(cy + px * 6 / 10 + 1, sp), x, sp, FONT_MEDIUM, kb_row_muted(k->th, foc));
    }
}

static void side(const dk_t *k) {
    int on = cheat_store_on_count(), all = cheat_store_file_count() + cheat_store_mine_count(), cells = all < 24 ? all : 24;
    int lit = all <= 24 ? on : on * 24 / all;
    char s[96];
    const cs_entry_t *c = g_gc.fld ? NULL : cheat_store_get(gc_entry_at(g_gc.sel));
    if (on && !lit) lit = 1;
    dk_tile(k, (SDL_Rect){646, TOP, 372, 324});
    snprintf(s, sizeof(s), "%d", on);
    dots_text(k->r, s, 668, TOP + 18, 11.5f, k->th->text, DOTS_LEFT);
    dk_text(k, "on", 668 + dots_text_w(s, 11.5f) + 16, TOP + 100, 80, 26, 1, FONT_SEMIBOLD, k->th->text);
    gd_dots(k, 666, TOP + 172, 8, 3, 0, lit, 33, 0.76f, k->th->text);
    gd_dots(k, 666, TOP + 172, 8, 3, lit, cells, 33, 0.76f, k->th->track);
    if (g_gc.tab == CT_ALL && cheat_store_total() > cheat_store_count()) snprintf(s, sizeof(s), "The first %d of %d", cheat_store_count(), cheat_store_total());
    else snprintf(s, sizeof(s), "%d for this game", all);
    dk_text(k, s, 668, TOP + 284, 330, 18, 1, FONT_MEDIUM, k->th->muted);
    SDL_Rect q = {646, TOP + 336, 372, DK_BOT - 6 - TOP - 336};
    char tag[24], name[CS_DESC];
    const char *say = "Cheats that are on work when you go back to the game.";
    dk_tile(k, q);
    if (c && c->kind == CS_CHEAT) snprintf(name, sizeof(name), "%s", split(c->desc, tag, sizeof(tag)));
    else { snprintf(name, sizeof(name), "%s", g_gc.fld ? "Filter" : "Your own code"); say = g_gc.fld ? "Shows only the cheats with that word." : "One you found yourself. It stays when the cheat list changes."; }
    int y = q.y + 20 + dk_title(k, name, 668, q.y + 20, 330, 34, 22, 3, k->th->text) + 12;
    if (c) y += dk_text(k, from(c), 668, y, 330, 18, 1, FONT_MEDIUM, k->th->text) + 8;
    int lh = ui_px(18) * 14 / 10, room = (q.y + q.h - 14 - y) / lh;
    if (room > 0) dk_text(k, say, 668, y, 330, 18, room, FONT_MEDIUM, k->th->muted);
}

static void empty(const dk_t *k) {
    char s[200];
    const char *t = "No cheats for this game";
    int keys = g_gc.tab == CT_ALL && !cheat_store_count() ? g_gc.nvis : 0;
    if (!cheat_store_supported()) { t = "No cheats here"; snprintf(s, sizeof(s), "The emulator %s can't use codes.", g_gc.core); }
    else if (!cheat_store_sys()[0]) { t = "No cheats here"; snprintf(s, sizeof(s), "Arcade games use cheat files of their own."); }
    else if (g_gc.filter[0]) { t = "Nothing found"; snprintf(s, sizeof(s), "No cheat has \xE2\x80\x9C%.60s\xE2\x80\x9D in its name.", g_gc.filter); }
    else if (g_gc.tab == CT_ON) { t = "None on"; snprintf(s, sizeof(s), "Turn one on under All."); }
    else if (cheat_db_has(cheat_store_sys())) snprintf(s, sizeof(s), "Pick a cheat list by name, or add your own code.");
    else snprintf(s, sizeof(s), "Add your own code, or copy a .cht file to SD1/cheats/%s.", cheat_store_sys());
    dk_empty(k, (SDL_Rect){6, TOP, 1012, DK_BOT - 6 - TOP - (keys ? 96 : 0)}, "cards", t, s);
    for (int i = 0, w = keys ? (1012 - 12 * (keys - 1)) / keys : 0; i < keys; ++i)
        gd_choice(k, (SDL_Rect){6 + i * (w + 12), DK_BOT - 90, w, 84}, gc_entry_at(i) == CK_PICK ? "Pick a list" : "Add a code", g_gc.sel == i);
}

void gc_dots_list(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = gd_kit(ctx, r);
    char t[3][24];
    int n = 0, y0 = TOP, sel_y = 0, all = 0;
    static int at;
    gd_page(&k);
    snprintf(t[0], 24, "All %d", cheat_store_file_count() + cheat_store_mine_count());
    snprintf(t[1], 24, "On %d", cheat_store_on_count());
    snprintf(t[2], 24, "Mine %d", cheat_store_mine_count());
    dk_tabs(&k, (const char *const[]){t[0], t[1], t[2]}, 3, g_gc.tab);
    for (int i = 0; i < g_gc.nvis; ++i) {
        n += gc_entry_at(i) >= 0 || gc_entry_at(i) == CK_ADD;
        if (i == g_gc.sel) sel_y = all;
        all += item_h(i);
    }
    if (!n || (g_gc.tab == CT_ALL && !cheat_store_count())) { empty(&k); return; }
    if (cheat_store_count() > 0) {
        char f[120];
        snprintf(f, sizeof(f), g_gc.filter[0] ? "\xE2\x80\x9C%.96s\xE2\x80\x9D" : "Filter cheats", g_gc.filter);
        dk_row(&k, (SDL_Rect){12, y0, 622, step() - 6}, &(dk_row_t){.label = f, .pic = "find", .off = !g_gc.filter[0]}, g_gc.fld, 0);
        y0 += step();
    }
    int box = DK_BOT - y0;
    if (!g_gc.scroll.init) at = 0;
    if (sel_y < at) at = sel_y;
    if (sel_y + step() > at + box) at = sel_y + step() - box;
    if (at > all - box) at = all - box;
    if (at < 0 || g_gc.sel == 0) at = 0;
    int sy = motion_follow(&g_gc.scroll, at, MO_SCROLL);
    SDL_Rect clip = {0, y0 - 2, 640, box + 2};
    SDL_RenderSetClipRect(r, &clip);
    for (int i = 0, y = y0 - sy; i < g_gc.nvis && y < DK_BOT; y += item_h(i++)) if (y + item_h(i) > y0) item(&k, i, y);
    SDL_RenderSetClipRect(r, NULL);
    side(&k);
}

void gc_dots_sheet(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = gd_kit(ctx, r);
    dk_row_t w[SR_COUNT];
    char t[SR_COUNT][64], sub[SR_COUNT][64], v[SR_COUNT][CDB_NAME];
    for (int i = 0; i < g_gc.sh_n; ++i) {
        int row = g_gc.sh_rows[i], o = row == SR_START ? CSO_START : row == SR_CODES ? CSO_CODES : row == SR_WARN ? CSO_WARN : -1;
        gc_sheet_text(row, t[i], sizeof(t[i]), sub[i], sizeof(sub[i]), v[i], sizeof(v[i]));
        if (o >= 0) snprintf(v[i], sizeof(v[i]), "%s", cheat_store_opt(o) ? "On" : "Off");
        w[i] = (dk_row_t){.label = t[i], .sub = sub[i], .value = v[i], .go = row == SR_ADD || row == SR_EDIT || row == SR_FILE, .danger = row == SR_DELETE};
    }
    dk_menu(&k, "Cheats", w, g_gc.sh_n, g_gc.sh_sel);
}

void gc_dots_warn(app_ctx_t *ctx, SDL_Renderer *r) {
    static const char *const body = "Cheats can crash a game or break its in-game save. PocketOS keeps a save state from just before, called \xE2\x80\x9C" "Before cheats\xE2\x80\x9D.";
    dk_t k = gd_kit(ctx, r), dry = {NULL, k.f, k.th};
    int w = 764, x = (SCREEN_W - w) / 2, kh = ui_px(72), kw = (w - 52) / 2, th = dk_title(&dry, "Turn on cheats?", 0, 0, w - 76, 44, 30, 2, k.th->text);
    int bh = dk_text(&dry, body, 0, 0, w - 76, 22, 5, FONT_MEDIUM, k.th->text), h = 34 + th + 14 + bh + 34 + 2 * kh + 12 + 20, y = (DK_BOT - h) / 2;
    kb_veil(r, k.th, 0, 0, SCREEN_W, DK_BOT);
    draw_rrect(r, x, y, w, h, 26, k.th->surface);
    dk_title(&k, "Turn on cheats?", x + 38, y + 34, w - 76, 44, 30, 2, k.th->text);
    dk_text(&k, body, x + 38, y + 48 + th, w - 76, 22, 5, FONT_MEDIUM, k.th->muted);
    int ky = y + h - 20 - 2 * kh - 12;
    gd_choice(&k, (SDL_Rect){x + 20, ky, kw, kh}, "Turn on", g_gc.warn_sel == 0);
    gd_choice(&k, (SDL_Rect){x + 32 + kw, ky, kw, kh}, "Cancel", g_gc.warn_sel == 1);
    gd_choice(&k, (SDL_Rect){x + 20, ky + kh + 12, w - 40, kh}, "Turn on, don't ask again", g_gc.warn_sel == 2);
}

void gc_dots_picker(app_ctx_t *ctx, SDL_Renderer *r, int search, const char *say) {
    dk_t k = gd_kit(ctx, r);
    int n = g_gc.pk_n + search + 1, vis = (DK_BOT - 126) / step(), first = gd_first(g_gc.pk_sel, n, vis);
    gd_page(&k);
    dk_head(&k, "Cheat list", NULL);
    dk_text(&k, say, 30, 82, 964, 20, 1, FONT_MEDIUM, k.th->muted);
    for (int i = first; i < n && i < first + vis; ++i) {
        char c[24];
        dk_row_t w = {.label = i < g_gc.pk_n ? g_gc.pk_rows[i].name : i == g_gc.pk_n && search ? "Search by name" : "No cheat list"};
        if (i < g_gc.pk_n) {
            snprintf(c, sizeof(c), g_gc.pk_rows[i].count == 1 ? "1 cheat" : "%d cheats", g_gc.pk_rows[i].count);
            w.value = c;
            if (g_gc.pk_rows[i].close) w.sub = g_gc.pk_region && !g_gc.pk_search ? "Another version" : "Close match";
        } else w.go = i == g_gc.pk_n && search;
        dk_row(&k, (SDL_Rect){12, 122 + (i - first) * step(), 1000, step() - 6}, &w, i == g_gc.pk_sel, i == n - 1);
    }
}
