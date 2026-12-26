/* SPDX-License-Identifier: AGPL-3.0-only */
/* Options in columns: this game, this system, all games (games_opts.h). */
#include "domains/games/games_opts.h"
#include "core/kb.h"
#include "core/ui.h"
#include "domains/games/art_priv.h"
#include "domains/games/games_bios.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_view.h"
#include "domains/games/games_wall.h"

#include <stdio.h>
#include <string.h>

#define MAX_ROWS 5
typedef struct { const char *head; char sub[96]; gopt_t o[MAX_ROWS]; int n; } col_t;

static int   g_open, g_x, g_y, g_con = -1, g_fav, g_nc;   /* g_con: a system with art and cores, else -1 */
static int   g_tab_con, g_done;
static char  g_done_sub[48];   /* of the focused game: "14 h 10 min played" / "finished 21 dec" */
static col_t g_col[3];

/* The folder of a system, NULL for every system game art includes. */
static const char *folder_of(int con) { return con >= 0 ? games_lib_console(con)->folder : NULL; }

static col_t *column(const char *head, const char *sub) {
    col_t *c = &g_col[g_nc++];
    memset(c, 0, sizeof(*c));
    c->head = head;
    snprintf(c->sub, sizeof(c->sub), "%.95s", sub);
    return c;
}

static void row(col_t *c, gopt_t o) { if (c->n < MAX_ROWS) c->o[c->n++] = o; }

static void done_words(const game_rom_t *rom) {
    const game_facts_t *k = games_facts(rom, 1);
    g_done = rom->finished;
    g_done_sub[0] = '\0';
    if (g_done && k->finished[0]) snprintf(g_done_sub, sizeof(g_done_sub), "Finished %s", k->finished);
    else if (!g_done && k->time[0]) snprintf(g_done_sub, sizeof(g_done_sub), "%s played", k->time);
}

void games_opts_open(int tab_con, const game_rom_t *rom) {
    int ports = tab_con >= 0 && tab_con == games_ports_con();
    g_tab_con = tab_con;
    g_con = tab_con >= 0 && !ports ? tab_con : -1;
    g_open = 1;
    g_x = g_y = g_nc = 0;
    art_sync_roots();
    if (!art_job_summary()->loaded) art_job_refresh_summary();   /* counts for the rows (no network) */
    if (rom) {
        col_t *c = column("This game", rom->title);
        int port = rom->con == games_ports_con();
        g_fav = rom->favorite;
        row(c, GOPT_FAV);
        done_words(rom);
        row(c, GOPT_DONE);
        if (games_has_spot(rom)) row(c, GOPT_FRESH);   /* never first: Y then A must not start a game */
        if (!port) row(c, GOPT_FIX);   /* its cover, name and details */
        row(c, GOPT_ABOUT);
    }
    if (g_con >= 0) {
        col_t *c = column("This system", games_wall_label(g_con));
        const bios_group_t *gs[1];
        row(c, GOPT_COVERS_SYS);
        row(c, GOPT_VIEW);
        if (games_bios_groups(games_lib_console(g_con)->folder, gs, 1) > 0) row(c, GOPT_BIOS);
    } else if (tab_con == WALL_TAB_FAV && games_lib_fav_count() > 0) row(column("Favorites", "This list"), GOPT_VIEW);
    col_t *c = column("All games", "Every system");
    row(c, GOPT_COVERS);
    row(c, GOPT_BIOS_ALL);
    row(c, GOPT_RESCAN);
    row(c, GOPT_FIND);
}

void games_opts_close(void) { g_open = 0; }
int  games_opts_is_open(void) { return g_open; }
const char *games_opts_hint(void) { return "[A] Select  [B] Close"; }

gopt_t games_opts_on_action(input_action_t act) {
    if (act == ACT_BACK || act == ACT_SEC) g_open = 0;
    else if (act == ACT_LEFT && g_x > 0) --g_x;
    else if (act == ACT_RIGHT && g_x < g_nc - 1) ++g_x;
    else if (act == ACT_UP && g_y > 0) --g_y;
    else if (act == ACT_DOWN && g_y < g_col[g_x].n - 1) ++g_y;
    if (g_y >= g_col[g_x].n) g_y = g_col[g_x].n - 1;
    if (act != ACT_CONFIRM) return GOPT_NONE;
    g_open = 0;
    return g_col[g_x].o[g_y];
}

static const char *row_text(gopt_t o, char *detail, size_t dc) {
    detail[0] = '\0';
    switch (o) {
    case GOPT_FAV:   return g_fav ? "Remove from favorites" : "Add to favorites";
    case GOPT_DONE:  snprintf(detail, dc, "%s", g_done_sub); return g_done ? "Mark as not finished" : "Mark as finished";
    case GOPT_FRESH: snprintf(detail, dc, "Your spot is kept"); return "Start fresh";
    case GOPT_FIX:   return "Cover and name";
    case GOPT_ABOUT: return "About this game";
    case GOPT_VIEW:  return games_view_of(g_tab_con) == GV_LIST ? "Show as pictures" : "Show as a list";
    case GOPT_BIOS: {
        int st = games_bios_sys_status(g_con);
        snprintf(detail, dc, "%s", st == BIOS_SYS_MISSING ? "Missing" : st == BIOS_SYS_BAD ? "Doesn't match"
                                 : st == BIOS_SYS_UNKNOWN ? "" : "Ready");
        return "BIOS files";
    }
    case GOPT_COVERS_SYS:
    case GOPT_COVERS: {   /* how far the job is, when it works on what the column is about */
        const art_status_t *st = art_job_status();
        const char *folder = o == GOPT_COVERS ? NULL : folder_of(g_con);
        char a[24], b[24];
        if (!art_job_exists() || (folder && strcmp(st->only, folder) != 0)) { art_missing_words(folder, detail, dc); return "Covers"; }
        art_fmt_count(a, sizeof(a), st->done);
        art_fmt_count(b, sizeof(b), st->total);
        snprintf(detail, dc, "%s%s of %s", art_job_running() ? "" : "Paused \xC2\xB7 ", a, b);
        return "Covers";
    }
    case GOPT_BIOS_ALL: return "BIOS files";
    case GOPT_RESCAN:   return "Rescan rom folders";
    case GOPT_FIND:     snprintf(detail, dc, "Search by name"); return "Find a game";
    default:            return "";
    }
}

void games_opts_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!g_open) return;
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    static kb_slide_t slide;
    static int was_x = -1;
    int con = ui_console(), rows = 0;
    for (int i = 0; i < g_nc; ++i) if (g_col[i].n > rows) rows = g_col[i].n;
    int cw = con ? (g_nc == 1 ? 480 : 293) : g_nc == 1 ? 400 : 272, gx = con ? 16 : 12, pad = 24;
    int hp = con ? ui_px(24) : 20, sp = con ? ui_px(20) : 16, lp = con ? ui_px(22) : 18, dp = con ? ui_px(20) : 16;
    int head = con ? ui_px(72) : 60, foot = con ? ui_px(56) : 46, ch = con ? ui_px(84) : 60, gy = con ? (ch > 90 ? 8 : 12) : 8;
    int top = ui_content_top(), room = ui_content_bot() - top;
    int fit = (room - 12 - head - 16 - foot - (rows - 1) * gy) / rows;
    if (con && rows == MAX_ROWS && ch > 68) ch = ui_px(68);
    if (ch > fit) ch = fit;
    int w = 2 * pad + g_nc * cw + (g_nc - 1) * gx, h = head + 16 + rows * ch + (rows - 1) * gy + foot;
    int x0 = (SCREEN_W - w) / 2, y0 = top + (room - h) / 2, cy0 = y0 + head + 16;
    kb_veil(r, th, 0, 0, SCREEN_W, ui_content_bot());
    draw_rrect_bordered(r, x0, y0, w, h, con ? 32 : KB_R_PANEL, KB_PANEL_EDGE, th->bg, th->control);
    for (int i = 0; i < g_nc; ++i) {
        int x = x0 + pad + i * (cw + gx);
        font_draw(f, r, g_col[i].head, x + 4, kb_ty(y0 + 16 + hp / 2 + 2, hp), hp, FONT_BOLD, th->text);
        font_draw_ellipsis(f, r, g_col[i].sub, x + 4, kb_ty(y0 + 16 + hp + 8 + sp / 2 + 2, sp), cw - 8, sp, FONT_MEDIUM, th->muted);
        for (int k = 0; k < g_col[i].n; ++k) draw_rrect(r, x, cy0 + k * (ch + gy), cw, ch, con ? 20 : KB_R_ROW, th->surface);
    }
    if (was_x != g_x) kb_slide_jump(&slide);   /* another column, or just opened */
    was_x = g_x;
    kb_focus_slide(r, th, &slide, x0 + pad + g_x * (cw + gx), cy0 + g_y * (ch + gy), cw, ch);
    for (int i = 0; i < g_nc; ++i)
        for (int k = 0; k < g_col[i].n; ++k) {
            char d[64];
            const char *l = row_text(g_col[i].o[k], d, sizeof(d));
            int foc = i == g_x && k == g_y, x = x0 + pad + i * (cw + gx) + (con ? 20 : 16), mid = cy0 + k * (ch + gy) + ch / 2;
            int tw = cw - (con ? 36 : 32), up = d[0] ? (dp + 8) / 2 : 0, dn = d[0] ? (lp + 6) / 2 : 0;
            int px = lp;   /* at large text sizes a long label gives way before it is cut */
            while (px > dp && font_measure(f, l, px, FONT_SEMIBOLD) > tw) --px;
            font_draw_ellipsis(f, r, l, x, kb_ty(mid - up, px), tw, px, FONT_SEMIBOLD, kb_row_fg(th, foc));
            int dx = dp;   /* counts are never cut: the sub-line gives way down to 16 px */
            while (dx > 16 && font_measure(f, d, dx, FONT_MEDIUM) > tw) --dx;
            if (d[0]) font_draw_ellipsis(f, r, d, x, kb_ty(mid + dn, dp) + (dp - dx) / 2, tw, dx, FONT_MEDIUM, kb_row_muted(th, foc));
        }
    font_draw_ellipsis(f, r, ART_SOURCE_LINE, x0 + pad + 4, kb_ty(y0 + h - foot / 2, dp), w - 2 * pad - 8, dp, FONT_REGULAR, th->muted);
}
