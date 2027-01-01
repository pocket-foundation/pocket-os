/* SPDX-License-Identifier: AGPL-3.0-only */
/* Covers: what opens over it. Y on a system, one game to fix, the two questions
 * that replace something, and the page about matching. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/covers_priv.h"
#include "domains/games/covers_dots.h"
#include "core/ui.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W_GET = 0, W_AGAIN, W_USE_ALL, W_LEAVE, W_DELETE, W_YES, W_SEARCH, W_SKIP };
#define MAX_ROWS 5
static cov_sheet_t g_cur;
static int         g_n, g_y, g_armed, g_what[MAX_ROWS], g_scope;
static char        g_lab[MAX_ROWS][48], g_val[MAX_ROWS][40], g_title[160], g_sub[128], g_folder[24];
static art_game_t  g_game;

static void row(int what, const char *label, const char *val) {
    g_what[g_n] = what;
    snprintf(g_lab[g_n], sizeof(g_lab[0]), "%s", label);
    snprintf(g_val[g_n++], sizeof(g_val[0]), "%s", val);
}

static void open_as(cov_sheet_t s) { g_cur = s; g_n = g_y = g_armed = 0; }

void cov_sheet_sys(const char *folder) {
    const art_summary_t *s = art_job_summary();
    const art_sys_t *y = NULL;
    for (int i = 0; i < s->n; ++i) if (!strcmp(s->sys[i].folder, folder)) y = &s->sys[i];
    if (!y) return;
    open_as(CH_SYS);
    char a[24], b[24], v[48];
    snprintf(g_folder, sizeof(g_folder), "%s", folder);
    art_sys_name(folder, g_title, sizeof(g_title));
    art_fmt_count(a, sizeof(a), y->with_art);
    art_fmt_count(b, sizeof(b), y->games);
    snprintf(g_sub, sizeof(g_sub), "%s of %s games have a cover", a, b);
    g_scope = art_auto_scope(folder);
    art_est_t e = art_estimate(folder, g_scope, art_pref_kinds());
    int n = g_scope == ART_SCOPE_DETAILS ? e.details : e.games;
    if (n > 0) {
        art_fmt_count(a, sizeof(a), n);
        snprintf(v, sizeof(v), "%s %s", a, g_scope == ART_SCOPE_DETAILS ? (n == 1 ? "game" : "games") : g_scope == ART_SCOPE_RETRY ? "not found" : n == 1 ? "cover" : "covers");
        row(W_GET, g_scope == ART_SCOPE_RETRY ? "Look again" : g_scope == ART_SCOPE_DETAILS ? "Get the missing details" : "Get what is missing", v);
    }
    row(W_AGAIN, "Get the details again", "Covers are kept");
    if (y->check > 0) {
        art_fmt_count(a, sizeof(a), y->check);
        snprintf(v, sizeof(v), "%s to check", a);
        row(W_USE_ALL, "Say yes to all suggestions", v);
    }
    row(W_LEAVE, art_included(folder) ? "Leave this system out" : "Include this system", "");
    if (y->files > 0) {
        art_fmt_bytes(a, sizeof(a), y->bytes);
        snprintf(v, sizeof(v), "Frees %s", a);
        row(W_DELETE, "Delete its covers", v);
    }
}

void cov_sheet_fix(const art_game_t *g) {
    char t[96];
    open_as(CH_FIX);
    g_game = *g;
    int check = g->state == AST_CHECK && g->art[0];
    snprintf(g_title, sizeof(g_title), "%s", g->stem);
    if (check) { art_clean_title(g->art, t, sizeof(t)); snprintf(g_sub, sizeof(g_sub), "Is this %s?", t); }
    else snprintf(g_sub, sizeof(g_sub), "Nothing found under this name");
    if (check) row(W_YES, "Yes, that's it", "");
    row(W_SEARCH, check ? "No, search by name" : "Search by name", "");
    row(W_SKIP, "Don't look for this one", "");
}

void cov_sheet_ask(cov_sheet_t s, const char *folder) {
    open_as(s);
    snprintf(g_folder, sizeof(g_folder), "%s", folder ? folder : "");
}

cov_sheet_t cov_sheet_shown(void) { return g_cur; }
void        cov_sheet_close(void) { g_cur = CH_NONE; }

const char *cov_sheet_hint(void) {
    if (g_cur == CH_HELP) return "[B] Back";
    return g_armed ? "[A] Delete  [B] Keep" : "[A] Choose  [B] Back";
}

/* One change of a game or a system; the helper runs one at a time. */
static int command(app_ctx_t *ctx, int tag, const char *const *a) {
    if (art_cmd_busy(ART_CMD_SET) || art_cmd_busy(ART_CMD_ACCEPT_ALL) || art_cmd_busy(ART_CMD_DELETE)) {
        shell_toast(ctx, "Still saving the last one", 0);
        return 0;
    }
    if (art_cmd_start(tag, 1, a) == 0) return 1;
    shell_toast(ctx, "Covers are not part of this build", 1);
    return 0;
}

static void game_done(app_ctx_t *ctx, int yes) {
    const char *a[] = {"set", "--system", g_game.folder, "--file", g_game.rel, yes ? "--accept" : "--skip", yes ? NULL : "on", NULL};
    if (!command(ctx, ART_CMD_SET, a)) return;
    if (yes) games_cover_forget_file(g_game.image);
    art_data_drop(g_game.folder, g_game.rel);
    shell_toast(ctx, yes ? "Cover saved" : "Left alone", 0);
}

static void pick(app_ctx_t *ctx, int what) {
    const char *all[] = {"accept-all", "--system", g_folder, NULL}, *del[] = {"delete-art", "--system", g_folder, NULL};
    if (what == W_DELETE && !g_armed) { g_armed = 1; return; }
    g_armed = 0;
    g_cur = CH_NONE;
    switch (what) {
    case W_GET:     cov_start(ctx, g_folder, g_scope); break;
    case W_AGAIN:
        if (art_details_wanted()) cov_sheet_ask(CH_ASK_DETAILS, g_folder);
        else shell_toast(ctx, "Turn on a detail first: year, genre or players", 0);
        break;
    case W_USE_ALL: command(ctx, ART_CMD_ACCEPT_ALL, all); break;
    case W_LEAVE:   art_set_included(g_folder, !art_included(g_folder)); art_data_free(); break;   /* its games leave the list too */
    case W_DELETE:  command(ctx, ART_CMD_DELETE, del); break;
    case W_YES:     game_done(ctx, 1); break;
    case W_SKIP:    game_done(ctx, 0); break;
    case W_SEARCH:  art_fix_search(&g_game); break;
    default: break;
    }
}

void cov_sheet_action(app_ctx_t *ctx, input_action_t act) {
    if (g_cur == CH_HELP) { if (act == ACT_BACK || act == ACT_CONFIRM) g_cur = CH_NONE; return; }
    if (act == ACT_BACK && g_armed) { g_armed = 0; return; }
    if (act == ACT_BACK) { g_cur = CH_NONE; return; }
    if (g_cur == CH_ASK_DETAILS || g_cur == CH_ASK_REPLACE) {
        if (act == ACT_LEFT || act == ACT_RIGHT) g_y = !g_y;
        if (act != ACT_CONFIRM) return;
        int all = g_cur == CH_ASK_REPLACE;
        g_cur = CH_NONE;
        if (g_y) cov_start(ctx, g_folder[0] ? g_folder : NULL, all ? ART_SCOPE_REPLACE : ART_SCOPE_DETAILS_ALL);
        return;
    }
    if (act == ACT_SEC) { g_cur = CH_NONE; return; }
    if (act == ACT_UP || act == ACT_DOWN) {
        g_armed = 0;
        if (act == ACT_UP && g_y > 0) --g_y;
        if (act == ACT_DOWN && g_y < g_n - 1) ++g_y;
    }
    if (act == ACT_CONFIRM) pick(ctx, g_what[g_y]);
}

void cov_sheet_poll(app_ctx_t *ctx) {
    int code = 0;
    const char *out = NULL;
    size_t len = 0;
    for (int tag = ART_CMD_DELETE; tag >= ART_CMD_ACCEPT_ALL; --tag) {
        if (!art_cmd_take(tag, &code, &out, &len)) continue;
        const char *ok = strstr(out, "ok\t");
        shell_toast(ctx, code != 0 || !ok ? "Couldn't change the covers. Try again" : tag == ART_CMD_DELETE ? "Covers deleted" : "Covers saved", code != 0 || !ok);
        games_cover_flush();
        art_job_refresh_summary();
        art_data_reload();
    }
}

/* ---- drawing ---- */

static void list_render(app_ctx_t *ctx, SDL_Renderer *r) {
    static kb_slide_t slide;
    if (ui_dots()) {
        cov_dots_menu(ctx, r, &(cov_menu_t){g_title, g_sub, g_lab, g_val, g_n, g_y, g_armed, g_cur == CH_FIX ? &g_game : NULL});
        return;
    }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), w = con ? 680 : 660, pad = 20, gy = 8, ch = con ? ui_px(84) : 66, pic = g_cur == CH_FIX && g_game.image[0] && g_game.state == AST_CHECK;
    int hp = con ? ui_px(28) : 24, sp = con ? ui_px(20) : 17, lp = con ? ui_px(24) : 20;
    int head = 24 + hp + 10 + sp + 18, top = ui_content_top() + 8, room = ui_content_bot() - 8 - top, ph = pic ? 180 : 0;
    int rest = room - head - (pic ? 16 : 0) - 24 - (g_n - 1) * gy;
    if (pic && ph + g_n * ch > rest) ph = 140;
    if (ph + g_n * ch > rest) ch = (rest - ph) / g_n;   /* large text: shorter rows, never cut */
    int h = head + (pic ? ph + 16 : 0) + g_n * ch + (g_n - 1) * gy + 24, x = (SCREEN_W - w) / 2, y = top + (room - h) / 2, tw = w - 2 * pad;
    kb_veil(r, th, 0, 0, SCREEN_W, ui_content_bot());
    draw_rrect_bordered(r, x, y, w, h, con ? 32 : KB_R_PANEL, KB_PANEL_EDGE, th->bg, th->control);
    font_draw_ellipsis(f, r, g_title, x + pad + 8, kb_ty(y + 24 + hp / 2, hp), tw - 16, hp, FONT_BOLD, th->text);
    font_draw_ellipsis(f, r, g_sub, x + pad + 8, kb_ty(y + 34 + hp + sp / 2, sp), tw - 16, sp, FONT_MEDIUM, th->muted);
    int ry = y + head;
    if (pic) { cov_thumb(ctx, r, (SDL_Rect){SCREEN_W / 2 - ph * 6 / 10, ry, ph * 6 / 5, ph}, 16, g_game.image, -1); ry += ph + 16; }
    for (int i = 0; i < g_n; ++i) draw_rrect(r, x + pad, ry + i * (ch + gy), tw, ch, con ? 20 : KB_R_ROW, th->surface);
    if (!g_armed) kb_focus_slide(r, th, &slide, x + pad, ry + g_y * (ch + gy), tw, ch);
    for (int i = 0; i < g_n; ++i) {
        int foc = i == g_y, yy = ry + i * (ch + gy), cy = yy + ch / 2, vw = g_val[i][0] ? font_measure(f, g_val[i], sp, FONT_MEDIUM) : 0;
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        if (foc && g_armed) fg = mu = kb_armed_row(r, th, x + pad, yy, tw, ch, 1);
        font_draw_right(f, r, g_val[i], x + pad + tw - 22, kb_ty(cy, sp), sp, FONT_MEDIUM, mu);
        font_draw_ellipsis(f, r, foc && g_armed ? ui_ab("Press A again to delete") : g_lab[i], x + pad + 22, kb_ty(cy, lp), tw - 60 - vw, lp,
                           FONT_SEMIBOLD, fg);
    }
}

static void help_render(app_ctx_t *ctx, SDL_Renderer *r) {
    static const char *const k[] = {
        "The game file is read first: a game the free libretro list knows gets its proper name, whatever the file is called.",
        "Then the name is looked up. Your game's own region comes first, then the one you prefer.",
        "Versions, betas, hacks and translations use the cover of the original game. Disc 2 uses the cover of disc 1.",
        "Short arcade names are known, too.",
        "A name that is only similar is never used without asking. You find it under To fix.",
    };
    if (ui_dots()) { cov_dots_help(ctx, r, k, (int)(sizeof(k) / sizeof(k[0]))); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), w = 760, x = (SCREEN_W - w) / 2, hp = con ? ui_px(28) : 24, px = con ? ui_px(22) : 18, lh = px + 10, lines = 0, n = (int)(sizeof(k) / sizeof(k[0]));
    for (int i = 0; i < n; ++i) lines += gui_wrap(NULL, f, k[i], 0, 0, w - 64, px, lh, 4, FONT_REGULAR, th->text);
    int h = 28 + hp + 20 + lines * lh + (n - 1) * 10 + 28, top = ui_content_top(), y = top + (ui_content_bot() - top - h) / 2;
    kb_veil(r, th, 0, 0, SCREEN_W, ui_content_bot());
    draw_rrect_bordered(r, x, y, w, h, con ? 32 : KB_R_PANEL, KB_PANEL_EDGE, th->bg, th->control);
    font_draw(f, r, "How games are matched", x + 32, kb_ty(y + 28 + hp / 2, hp), hp, FONT_BOLD, th->text);
    y += 28 + hp + 20;
    for (int i = 0; i < n; ++i) y += gui_wrap(r, f, k[i], x + 32, kb_ty(y + lh / 2, px), w - 64, px, lh, 4, FONT_REGULAR, th->text) * lh + 10;
}

void cov_sheet_render(app_ctx_t *ctx, SDL_Renderer *r) {
    char b[320], a[24], t[32];
    const char *f = g_folder[0] ? g_folder : NULL;
    if (g_cur == CH_HELP) help_render(ctx, r);
    else if (g_cur == CH_SYS || g_cur == CH_FIX) list_render(ctx, r);
    else if (g_cur == CH_ASK_DETAILS) {
        art_est_t e = art_estimate(f, ART_SCOPE_DETAILS_ALL, art_pref_kinds());
        art_fmt_count(a, sizeof(a), e.details);
        art_time_words(e.secs, t, sizeof(t));
        snprintf(b, sizeof(b), "Year, maker, genre and players of %s game%s are looked up again. Covers and names are kept. Takes %s.", a, e.details == 1 ? "" : "s", t);
        art_dialog(ctx, r, "Get the details again?", b, "Not now", KEY_MOD, "Get again", KEY_PRI, g_y);
    } else if (g_cur == CH_ASK_REPLACE) {
        art_est_t e = art_estimate(NULL, ART_SCOPE_REPLACE, art_pref_kinds());
        art_fmt_count(a, sizeof(a), e.games);
        art_time_words(e.secs, t, sizeof(t));
        snprintf(b, sizeof(b), "The covers of %s game%s are downloaded again. Pictures you picked or copied yourself are kept. Takes %s.", a, e.games == 1 ? "" : "s", t);
        art_dialog(ctx, r, "Get all covers again?", b, "Not now", KEY_MOD, "Replace", KEY_PRI, g_y);
    }
}
