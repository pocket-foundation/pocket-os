/* SPDX-License-Identifier: AGPL-3.0-only */
/* About this game (games_about.h). */
#include "domains/games/games_about.h"
#include "core/kb.h"
#include "core/ui.h"
#include "domains/games/achv_data.h"
#include "domains/games/achv_list.h"
#include "domains/games/games_cell.h"
#include "domains/games/games_dash.h"
#include "domains/games/games_dots_about.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_time.h"
#include "domains/games/games_ui.h"
#include "domains/games/games_wall.h"

#include <stdio.h>
#include <string.h>

#define ROWS 18
static about_row_t g_row[ROWS];
static about_t  g_dots;                       /* what the page of the new look shows besides */
static char     g_title[96], g_path[384], g_time[32];
static const char *g_label, *g_start;         /* over the time; what A does, NULL = the game is gone */
static const game_rom_t *g_rom;               /* its cover: the sheet closes before a rescan */
static int      g_con, g_done, g_n, g_open, g_top, g_more;   /* first row shown; rows left under the last one */
static motion_t g_mo;
static char     g_span[24];
static int      g_achv;                       /* X shows its achievements (achv_list.h) */

static void add(const char *label, const char *value) {
    if (!value || !value[0] || g_n >= ROWS) return;
    g_row[g_n].label = label;
    snprintf(g_row[g_n++].value, sizeof(g_row[0].value), "%.383s", value);
}

static void add_num(const char *label, int n) {
    char b[16];
    snprintf(b, sizeof(b), "%d", n);
    if (n > 0) add(label, b);
}

/* The play record, the same for a game that is gone. */
static void record(const char *folder, const char *rel, const game_done_t *dn) {
    game_time_t t = {0, 0, 0, 0};
    game_sums_t s;
    char b[40];
    if (rel) games_time_get(folder, rel, &t);
    g_dots.plays = t.plays;
    gd_about_months(&g_dots, folder, rel);
    g_done = dn != NULL;
    if (dn) { games_day_text(dn->when, b, sizeof(b)); add("Finished", b[0] ? b : "Yes"); }
    snprintf(b, sizeof(b), t.plays == 1 ? "Once" : "%d times", t.plays);
    if (t.plays > 0) add("Played", b);
    games_stats_sums(&s);
    const char *span = games_span_label(&s);
    long long day[STATS_WEEK], sum = rel && span ? games_stats_days(folder, rel, STATS_WEEK, day) : 0;
    if (span && t.secs >= 60) {
        snprintf(g_span, sizeof(g_span), "%s", span);
        games_time_text(sum, b, sizeof(b));
        add(g_span, b[0] ? b : "0 min");
    }
    games_day_text(t.last, b, sizeof(b));
    if (t.plays > 0) add("Last played", b);
    games_day_text(t.first, b, sizeof(b));
    if (t.plays > 1) add("First played", b);
    games_time_text(t.secs, g_time, sizeof(g_time));
    if (!g_time[0]) snprintf(g_time, sizeof(g_time), "%s", t.plays > 0 ? "Under a minute" : "Not played yet");
    g_dots.nrec = g_n;
}

static void start(const char *title, const game_rom_t *rom, int con) {
    snprintf(g_title, sizeof(g_title), "%s", title);
    snprintf(g_path, sizeof(g_path), "%s", rom ? rom->path : "");
    g_rom = rom; g_con = con;
    g_label = rom ? "Play time" : "Not on the card any more";
    g_start = !rom ? NULL : games_block(rom) ? "Why" : games_will_continue(rom) ? "Continue" : "Play";
    g_dots.got = g_dots.of = 0;
    g_achv = 0; g_n = 0; g_top = 0; g_more = 0; g_open = 1;
    gui_sheet_open(&g_mo);
}

void games_about_open_stat(const game_stat_t *g) {
    if (g->rom) { games_about_open(g->rom); return; }
    int con = games_stat_con(g);
    start(g->title, NULL, con);
    record(g->folder, g->rel, games_done_of(g->folder, g->rel));
    if (con >= 0 && !ui_dots()) add("System", games_wall_label(con));
}

void games_about_open(const game_rom_t *rom) {
    const game_facts_t *k = games_facts(rom, 1);
    const game_console_t *c = games_lib_console(rom->con);
    const char *sl = strrchr(rom->path, '/'), *root = games_lib_root(rom->root), *rel = games_lib_rel(rom);
    char dir[384] = "";
    start(rom->title, rom, rom->con);
    record(c->folder, rel, rel ? games_done_of(c->folder, rel) : NULL);
    if (!ui_dots()) add("System", games_wall_label(rom->con));   /* there it stands under the cover */
    add("Made by", rom->maker);
    char genre[80];
    kb_sentence(genre, sizeof(genre), rom->genre ? rom->genre : "");
    add("Genre", genre);
    add("Released", k->released);
    add("Players", k->players);
    if (!ui_dots() || sscanf(k->achv, "%d of %d", &g_dots.got, &g_dots.of) != 2) add("Achievements", k->achv);
    g_achv = k->achv[0] != 0;
    add_num("Save states", k->slots);
    if (k->discs > 1) add_num("Discs", k->discs);
    if (k->needs_files) add("Files", "Needs game files");
    add("File", sl ? sl + 1 : rom->path);
    if (sl && root) {   /* from the card's own folder on: "SD1/roms/gba" */
        const char *p = root + strlen(root);
        for (int up = 0; p > root && up < 2; --p) if (p[-1] == '/' && ++up == 2) break;
        size_t skip = (size_t)(p - root);
        if (skip < (size_t)(sl - rom->path)) snprintf(dir, sizeof(dir), "%.*s", (int)(sl - rom->path - (long)skip), rom->path + skip);
    }
    add("Folder", dir);
    add("Size", rom->size_str);
    add("Emulator", c->core_name);
}

void games_about_close(void) { achv_list_close(); g_open = 0; g_rom = NULL; }

static void achievements(void) {
    char key[80];
    achv_key(games_lib_console(g_con)->folder, g_path, key, sizeof(key));
    if (achv_list_open(key, g_title)) achv_list_pictures();
}
int  games_about_is_open(void) { return g_open; }
const char *games_about_path(void) { return g_path; }

const char *games_about_hint(void) {
    static char h[80];
    if (achv_list_shown()) return achv_list_hint();
    snprintf(h, sizeof(h), "%s%s%s%s%s[B] Close", g_start ? "[A] " : "", g_start ? g_start : "", g_start ? "  " : "", g_achv ? "[X] Achievements  " : "", g_top || g_more ? "[Up/Down] Scroll  " : "");
    return h;
}

int games_about_on_action(input_action_t act) {
    if (achv_list_shown()) { achv_list_action(act); return 0; }
    if (act == ACT_BACK || act == ACT_SEC) games_about_close();
    else if (act == ACT_CTX && g_achv) achievements();
    else if (act == ACT_UP && g_top > 0) --g_top;
    else if (act == ACT_DOWN && g_more > 0) ++g_top;
    else if (act == ACT_CONFIRM && g_start) { games_about_close(); return 1; }
    return 0;
}

/* Cover, title and the play time, over the rows. */
static void head(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int cov) {
    int con = ui_console(), tp = con ? ui_px(32) : 26, tl = tp + 8, lp = con ? ui_px(20) : 16, np = con ? ui_px(44) : 30, d = con ? 38 : 30;
    const gcell_t box = {cov, cov, con ? 22 : 14, 8, 0, 0};
    if (g_rom) games_cell_draw(r, f, th, x, y, &box, g_rom);
    else games_cell_sys(r, f, th, x, y, &box, g_con);
    if (g_done) games_mark_done(r, th, x + cov + 6 - d, y + cov + 6 - d, d);
    int tx = x + cov + 28, tw = w - cov - 28, ny = y + cov - np / 2 - 2, ly = ny - np / 2 - lp / 2 - 8;
    int lines = ly - lp / 2 - y >= 2 * tl ? 2 : 1;
    gui_wrap(r, f, g_title, tx, kb_ty(y + tl / 2 - 2, tp), tw, tp, tl, lines, FONT_BOLD, th->text);
    font_draw(f, r, g_label, tx, kb_ty(ly, lp), lp, FONT_MEDIUM, th->muted);
    font_draw_tnum(f, r, g_time, tx, kb_ty(ny, np), np, FONT_BOLD, th->text);
}

void games_about_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!g_open) return;
    if (ui_dots()) {
        const dk_t k = {r, app_font(ctx), app_theme(ctx)};
        g_dots.rom = g_rom; g_dots.title = g_title; g_dots.time = g_time; g_dots.con = g_con;
        g_dots.row = g_row; g_dots.n = g_n; g_dots.top = g_top;
        g_more = gd_about_render(&k, &g_dots);
    }
    if (achv_list_shown()) { achv_list_render(ctx, r, 0); return; }
    if (ui_dots()) return;
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), px = con ? ui_px(22) : 18, rh = con ? ui_px(40) : 34;
    int w = con ? 912 : 800, x = (SCREEN_W - w) / 2, pad = con ? 32 : 28, vx = con ? ui_px(200) : 162, iw = w - 2 * pad;
    int bot = ui_content_bot(), maxh = bot - ui_content_top() - 8, cov = con ? ui_px(168) : 132, top = pad + cov + 20, body = 0;
    int lines[ROWS];
    for (int i = 0; i < g_n; ++i) {
        lines[i] = gui_wrap(NULL, f, g_row[i].value, 0, 0, iw - vx, px, rh - 6, 2, FONT_SEMIBOLD, th->text);
        body += rh + (lines[i] - 1) * (rh - 6);
    }
    int h = top + body + 20;
    if (h > maxh) h = maxh;
    int y = con ? bot - h + (int)((1.0f - motion_get(&g_mo)) * (float)motion_dx(40)) : (bot - h) / 2 + ui_content_top() / 2;
    kb_veil(r, th, 0, 0, SCREEN_W, bot);
    SDL_Rect keep, clip = {0, 0, SCREEN_W, bot};
    int had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &keep);
    SDL_RenderSetClipRect(r, &clip);
    draw_rrect_bordered(r, x, y, w, con ? h + 40 : h, con ? 34 : KB_R_PANEL, KB_PANEL_EDGE, th->bg, th->control);
    head(r, f, th, x + pad, y + pad, iw, cov);
    int ry = y + top, i = g_top, end = y + h - 12;
    for (; i < g_n; ++i) {
        int rh2 = rh + (lines[i] - 1) * (rh - 6);
        if (ry + rh2 > end) break;
        font_draw(f, r, g_row[i].label, x + pad, kb_ty(ry + rh / 2, px), px, FONT_SEMIBOLD, th->muted);
        gui_wrap(r, f, g_row[i].value, x + pad + vx, kb_ty(ry + rh / 2, px), iw - vx, px, rh - 6, 2, FONT_SEMIBOLD, th->text);
        ry += rh2;
    }
    g_more = g_n - i;
    SDL_RenderSetClipRect(r, had ? &keep : NULL);
}
