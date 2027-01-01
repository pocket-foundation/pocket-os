/* SPDX-License-Identifier: AGPL-3.0-only */
/* The first page of Games in the new look (games_dots.h): a tile for each tool and each system, wider the more games it has,
 * in the order of games_systems.c; ten dots on it are all its games, lit: played. The large tile tells about the chosen one. */
#include "core/clock.h"
#include "core/dots.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/motion.h"
#include "core/moves.h"
#include "core/page_move.h"
#include "core/prefs.h"
#include "core/ui.h"
#include "domains/games/art_priv.h"
#include "domains/games/games_art.h"
#include "domains/games/games_days.h"
#include "domains/games/games_dots_shelf.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_fav.h"
#include "domains/games/games_jump.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_refresh.h"
#include "domains/games/games_stats.h"
#include "domains/games/games_time.h"

#include <stdio.h>
#include <string.h>

#define ROWS_Y 326
#define SEEN     3    /* rows in view */

static int pitch(int rows) { return rows > SEEN ? 114 : 128; }   /* more rows than fit: the next one peeks in */

/* ---- the large tile ---- */

#define TX  36
#define TW 460
#define PX 522        /* the covers at its right */
#define PY  70
#define PH 216

static int words(const dk_t *k, const char *s, int y, int px, int lines, SDL_Color c) { return dk_text(k, s, TX, y, TW, px, lines, FONT_MEDIUM, c); }

static void covers(const dk_t *k, const wall_ref_t *v, int n, int rest) {
    int x = PX, w, h;
    for (int i = 0; i < n; ++i) {
        const game_rom_t *rom = games_wall_rom(&v[i]);
        gd_state_t st = gd_size(k->r, rom, 232, PH, rest, &w, &h);
        if (st == GD_NONE) continue;
        if (st == GD_WAIT && !rest) return;   /* on the way to another tile: no reading */
        if (x + w > 1002) return;
        SDL_Rect q = {x, PY + (PH - h) / 2, w, h};
        if (st == GD_WAIT || gd_cover(k, rom, q, 12, 0, k->th->surface, NULL) != GD_COVER) draw_rrect(k->r, q.x, q.y, w, h, 12, k->th->surface_2);
        x += w + 14;
    }
}

/* The games shown there: what was played last, else the first ones. */
static int faces(int con, wall_ref_t *v, int cap) {
    if (con == WALL_TAB_FAV) return games_fav_collect(v, cap);
    if (con == WALL_TAB_PICK) return games_jump_recent(v, cap);
    if (con < 0) return 0;
    const gd_sum_t *s = gd_sum(con);
    int n = 0, all = 0;
    const game_rom_t *roms = games_lib_roms(con, &all);
    for (; n < s->nbest && n < cap; ++n) v[n] = (wall_ref_t){(short)con, s->best[n]};
    for (int i = 0; i < all && n < cap; ++i) {
        int seen = games_is_portmaster(roms[i].path);
        for (int j = 0; j < s->nbest && !seen; ++j) seen = s->best[j] == i;
        if (!seen) v[n++] = (wall_ref_t){(short)con, (short)i};
    }
    return n;
}

/* The last seven days, each two dots wide. */
static void week(const dk_t *k) {
    static long long day[STATS_WEEK];
    static unsigned rev;
    static int today = -1;
    if (rev != games_time_rev() || today != games_days_today()) { rev = games_time_rev(); today = games_days_today(); games_stats_days(NULL, NULL, STATS_WEEK, day); }
    long long max = 0;
    struct tm t;
    clock_local(&t);
    for (int i = 0; i < STATS_WEEK; ++i) if (day[i] > max) max = day[i];
    for (int i = 0; i < STATS_WEEK; ++i) {
        int v[2] = {(int)day[i], (int)day[i]}, x = 560 + i * 62;
        char s[2] = {"SMTWTFS"[(t.tm_wday + 1 + i) % 7], 0};
        dk_sky(k, x, PY, v, 2, max > 0 ? (int)max : 1, 8, 19, -1);
        font_draw_center(k->f, k->r, s, x + 19, kb_ty(246, 18), 18, FONT_MEDIUM, i == STATS_WEEK - 1 ? k->th->text : k->th->muted);
    }
}

static void tool_words(int con, char *s, size_t cap) {
    char a[24], b[24];
    int n = games_lib_fav_count();
    if (con == WALL_TAB_FAV && n > 0) snprintf(s, cap, n == 1 ? "One game you marked with a heart" : "%d games you marked with a heart", n);
    else if (con == WALL_TAB_FAV) snprintf(s, cap, "%s", ui_ab("Press X on a game to keep it here"));
    else if (con == WALL_TAB_PICK) snprintf(s, cap, "A hand of cards, dealt from your own games");
    else if (con == WALL_TAB_REFRESH) games_refresh_words(s, cap);
    else if (con == WALL_TAB_SAVES) snprintf(s, cap, "Save states, BIOS files, systems and achievements");
    else if (con == WALL_TAB_COVERS && art_job_summary()->loaded) games_art_pane_words(s, cap);
    else if (con == WALL_TAB_COVERS) snprintf(s, cap, "Get covers, names and details for your games");
    else {
        static game_sums_t sum;
        static unsigned rev;
        static int day = -1;
        if (rev != games_time_rev() || day != games_days_today()) { rev = games_time_rev(); day = games_days_today(); games_stats_sums(&sum); }
        games_time_text(sum.total, a, sizeof(a));
        games_time_text(sum.week, b, sizeof(b));
        if (!a[0]) snprintf(s, cap, "How long you played, game by game");
        else snprintf(s, cap, b[0] ? "%s so far, %s in the last 7 days" : "%s so far", a, b);
    }
}

static const char *pic_of(int con) {
    return con == WALL_TAB_FAV ? "heart" : con == WALL_TAB_PICK ? "cards" : con == WALL_TAB_TIME ? "bars" : con == WALL_TAB_COVERS ? "pic" : con == WALL_TAB_REFRESH ? "again" : "chip";
}

static int tenth(int v, int n) { int t = n > 0 ? (v * 10 + n / 2) / n : 0; return !v || !n ? 0 : v >= n ? 10 : t < 1 ? 1 : t > 9 ? 9 : t; }

static void system_words(const dk_t *k, int con) {
    const gd_sum_t *g = gd_sum(con);
    const char *tag = gd_tag(con), *block = games_sys_block(con);
    float p = strlen(tag) > 3 ? 14 : 17;
    int y = 34 + (int)(7 * p) + 26, px = ui_px(28), sp = ui_px(20);
    char s[160], t[128];
    gd_tag_big(k, tag, 34, 34, p, k->th->text);
    font_draw_ellipsis(k->f, k->r, games_wall_label(con), TX, kb_ty(y, px), TW, px, FONT_SEMIBOLD, k->th->text);
    y += 14 + ui_px(28);
    if (!g->games) { words(k, con == games_ports_con() ? "Free games made for handhelds. PortMaster finds and installs them." : "No games yet", y - 14, 21, 3, k->th->muted); return; }
    dots_field(k->r, 30, y - 11, 10, 1, tenth(g->played, g->games), 22, 0.8f, k->th->text, k->th->track);
    snprintf(s, sizeof(s), "%d of %d played", g->played, g->games);
    font_draw_ellipsis(k->f, k->r, s, 266, kb_ty(y, sp), PX - 280, sp, FONT_MEDIUM, k->th->text);
    y += 20 + ui_px(27);
    if (block) {   /* why nothing starts there */
        int w = font_measure(k->f, block, sp, FONT_SEMIBOLD) + 28;
        draw_rrect(k->r, TX - 2, y - sp / 2 - 9, w, sp + 18, 12, k->th->inv_fill);
        font_draw(k->f, k->r, block, TX + 12, kb_ty(y, sp), sp, FONT_SEMIBOLD, k->th->inv_fg);
        return;
    }
    if (!g->nbest) { font_draw(k->f, k->r, "Not played yet", TX, kb_ty(y, sp), sp, FONT_MEDIUM, k->th->muted); return; }
    char ago[32] = "", end[40] = "";
    games_ago((time_t)g->last, ago, sizeof(ago));
    if (ago[0]) snprintf(end, sizeof(end), ", %s", ago);
    int x = TX + font_draw(k->f, k->r, "Last: ", TX, kb_ty(y, sp), sp, FONT_MEDIUM, k->th->muted), ew = font_measure(k->f, end, sp, FONT_MEDIUM);
    gd_line(k->f, games_lib_roms(con, NULL)[g->best[0]].title, "", sp, FONT_MEDIUM, TX + TW - x - ew, t, sizeof(t));
    snprintf(s, sizeof(s), "%s%s", t, end);
    font_draw(k->f, k->r, s, x, kb_ty(y, sp), sp, FONT_MEDIUM, k->th->muted);
}

static void about(const dk_t *k, int con, int rest) {
    char s[96];
    dk_tile(k, (SDL_Rect){6, 6, 1012, 308});
    clock_hm(s, sizeof(s), prefs_get()->time_24h);
    dots_text(k->r, s, 996, 26, 2.8f, k->th->text, DOTS_RIGHT);
    if (con >= 0) system_words(k, con);
    else {
        int y = 44 + dk_say(k, games_wall_label(con), TX, 44, TW + 20, 8, 5, 2, k->th->text) + 30;
        tool_words(con, s, sizeof(s));
        words(k, s, y, 22, 3, con == WALL_TAB_REFRESH && games_refresh_active() && !games_refresh_busy() ? k->th->text : k->th->muted);   /* a result is news */
    }
    wall_ref_t v[12];
    int n = faces(con, v, 12);
    if (n > 0) covers(k, v, n, rest);
    else if (con == WALL_TAB_TIME && clock_valid()) week(k);
    else if (con == WALL_TAB_REFRESH && games_refresh_active()) games_refresh_ring(k, 780, 168, 92, 16, k->th->text, k->th->track, DOTS_LIVE);
    else if (con != games_ports_con()) dots_pic(k->r, pic_of(con), 780, 176, 16, k->th->track, DOTS_CENTER);
    else dots_pic(k->r, "port", 780, 176, 16, k->th->track, DOTS_CENTER);
}

/* ---- the tiles ---- */

/* A reason in the room of a number. */
static const char *brief(const dk_t *k, const char *why, int px, int w) { return font_measure(k->f, why, px, FONT_MEDIUM) <= w ? why : strstr(why, "BIOS") ? "No BIOS" : strstr(why, "emulator") ? "No core" : "Not ready"; }

static void tile(const dk_t *k, SDL_Rect q, int con, int foc) {
    int on = kb_row_focused(foc), px = ui_px(20), sp = ui_px(18), cx = q.x + q.w / 2, up = (116 - q.h) / 2;   /* a lower tile gives up its margins */
    SDL_Color ink = on ? k->th->inv_fg : k->th->text, mu = on ? k->th->inv_muted : k->th->muted;
    draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_R, on ? k->th->inv_fill : k->th->surface);
    if (con < 0) {
        const char *n = games_wall_label_short(con);
        int w = font_measure(k->f, n, px, FONT_SEMIBOLD);
        while (w > q.w - 12 && px > 16) w = font_measure(k->f, n, --px, FONT_SEMIBOLD);
        dots_pic(k->r, pic_of(con), cx, q.y + 43 - up, 4.2f, ink, DOTS_CENTER);
        font_draw_center(k->f, k->r, n, cx, kb_ty(q.y + 90 - up, px), px, FONT_SEMIBOLD, ink);
        return;
    }
    if (games_refresh_busy()) {   /* dim until its folder is read, the spark on the one being read */
        int at = games_refresh_state(con);
        if (at < 2) ink = mu;
        if (at == 1) draw_disc(k->r, q.x + q.w - 20, q.y + 22, 12, DOTS_LIVE);
    }
    const gd_sum_t *g = gd_sum(con);
    const char *tag = gd_tag(con), *why = games_sys_block(con);
    float p = q.w > 130 ? 5 : 4;
    if (dots_caps_w(tag, p) > q.w - 26) p = (float)(q.w - 26) / (float)(6 * (int)strlen(tag) - 1);
    dots_caps(k->r, tag, q.x + 16, q.y + 18 - up, p, ink, DOTS_LEFT);
    char s[32];
    if (!g->games) snprintf(s, sizeof(s), "None yet");
    else snprintf(s, sizeof(s), q.w > 130 ? "%d game%s" : "%d", g->games, g->games == 1 ? "" : "s");
    while (sp > 16 && font_measure(k->f, why ? why : s, sp, FONT_MEDIUM) > q.w - 26) --sp;
    font_draw_ellipsis(k->f, k->r, why ? brief(k, why, sp, q.w - 26) : s, q.x + 17, kb_ty(q.y + 72 - up, sp), q.w - 24, sp, FONT_MEDIUM, mu);
    dots_field(k->r, q.x + 14, q.y + 90 - up, 10, 1, tenth(g->played, g->games), 9, 0.78f, ink, on ? DOTS_FOC_OFF : k->th->track);
}

/* A card without games: how to add some. */
static void nothing(const dk_t *k, int tab) {
    const theme_t *th = k->th;
    int px = ui_px(20), x;
    if (games_refresh_active()) about(k, games_wall_tab_con(tab), 1);   /* the tiles below stay: they say what to do */
    else dk_empty(k, (SDL_Rect){6, 6, 1012, 360}, "games", "No games yet", "Copy games to the card, one folder for each system. They show up here with their names, and Covers finds the pictures.");
    for (int i = 0; i < 2; ++i) {
        x = 6 + i * 512;
        dk_tile(k, (SDL_Rect){x, 378, 500, 192});
        font_draw(k->f, k->r, i ? "Then" : "On the card", x + 24, kb_ty(412, px), px, FONT_MEDIUM, th->muted);
        dk_text(k, i ? "It is right below. The games are here a moment later." : "gba, snes, psx and so on. Emulation settings, Systems shows them all.", x + 24, 486, 452, 19, 3, FONT_MEDIUM, th->muted);
    }
    font_draw(k->f, k->r, "SD1/roms/gba", 30, kb_ty(454, 27), 27, FONT_MONO, th->text);
    font_draw(k->f, k->r, "Refresh", 542, kb_ty(454, ui_px(24)), ui_px(24), FONT_SEMIBOLD, th->text);
}

/* ---- the page ---- */

static motion_t  g_mo;     /* the rows */
static int       g_sc;     /* how far they are, as drawn last */
static mv_flow_t g_fill;

static SDL_Rect box_rect(int i) {
    const gd_shelf_t *s = gd_shelf();
    const gd_box_t *b = &s->b[i];
    int pt = pitch(s->rows), bare = games_wall_no_games();
    return (SDL_Rect){b->x * 64 + 6, bare ? 582 : ROWS_Y + b->row * pt - g_sc, b->w * 64 - 12, bare ? 116 : pt - 12};
}

void gd_shelf_page(int tab, int close) { if (gd_shelf()->n) page_move(box_rect(gd_shelf_at(tab)), close); }

static void box(void *ud, int i, SDL_Rect q, int foc) { tile(ud, q, games_wall_tab_con(gd_shelf()->b[i].tab), foc); }

int gd_shelf_damage(int tab, SDL_Rect *out) {
    if (!gd_shelf()->n || gd_shelf_at(tab) != g_fill.to || motion_running(&g_mo) || games_refresh_active()) return 0;
    int n = mv_flow_damage(&g_fill, box_rect, out, 4);
    for (int i = 0; i < n; ++i) if (out[i].y < ROWS_Y - 6) { out[i].h -= ROWS_Y - 6 - out[i].y; out[i].y = ROWS_Y - 6; }
    return n;
}

void gd_shelf_render(app_ctx_t *ctx, SDL_Renderer *r, int tab, int rest) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    static int top;
    const gd_shelf_t *s = gd_shelf();
    int at = gd_shelf_at(tab), row = s->n ? s->b[at].row : 0, bare = games_wall_no_games();
    draw_rect(r, 0, 0, SCREEN_W, DK_BOT, k.th->bg);
    mv_flow_see(&g_fill, at, mv_act(), !games_refresh_active());
    if (bare) nothing(&k, tab);
    else if (mv_shows(r, (SDL_Rect){0, 0, SCREEN_W, ROWS_Y - 12})) about(&k, games_wall_tab_con(tab), rest);   /* else only the tiles move */
    ui_scroll_follow(&top, row, SEEN, s->rows);
    int pt = pitch(s->rows), last = s->rows * pt - 12 - (DK_BOT - 6 - ROWS_Y), to = top * pt;
    g_sc = motion_follow(&g_mo, s->rows > SEEN && to > last ? last : to, MO_SCROLL);
    mv_clip_t c;
    if (!mv_clip(r, (SDL_Rect){0, ROWS_Y - 6, SCREEN_W, DK_BOT - ROWS_Y + 6}, &c)) return;
    for (int i = 0; i < s->n; ++i) {
        SDL_Rect q = box_rect(i);
        if (q.y + q.h > ROWS_Y - 6 && q.y < DK_BOT && mv_shows(r, (SDL_Rect){q.x - 6, q.y - 6, q.w + 12, q.h + 12})) mv_flow_tile(r, &g_fill, i, q, box, &k);
    }
    mv_unclip(r, &c);
}
